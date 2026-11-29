#include "test_framework.h"
#include <coral/coral.h>

#include <csignal>
#include <filesystem>

CORAL_TEST(system_io, config_logger_file_object_and_watcher) {
    const std::string temp_dir =
        (std::filesystem::temp_directory_path() / ("coral_test_" + coral::uuid_v4())).generic_string();
    CORAL_EXPECT_TRUE(coral::create_directories(temp_dir));
    CORAL_DEFER({
        std::error_code ec;
        std::filesystem::remove_all(temp_dir, ec);
    });

    const std::string cfg_path = temp_dir + "/app.ini";
    coral::file_object cfg_file(cfg_path);
    cfg_file.write_atomic(
        "[server]\n"
        "host = 127.0.0.1 # loopback\n"
        "port = 9100\n"
        "enabled = TRUE\n");
    CORAL_EXPECT_TRUE(cfg_file.exists());
    CORAL_EXPECT_EQ(cfg_file.read_lines().size(), 4u);

    CORAL_EXPECT_TRUE(coral::config::instance()->init(cfg_path));
    CORAL_EXPECT_EQ(coral::config::instance()->get_value("server.host"), "127.0.0.1");
    CORAL_EXPECT_EQ(coral::config::instance()->get_int("server.port"), 9100);
    CORAL_EXPECT_TRUE(coral::config::instance()->get_bool("server.enabled"));

    std::ostringstream log_oss;
    coral::log_manager::set_level(coral::log_level_none);
    coral::log_manager::write(log_oss, "boom", coral::log_level_error);
    CORAL_EXPECT_EQ(log_oss.str(), "ERROR:boom");

    coral::log_manager::set_log_directory(temp_dir + "/logs");
    coral::log_manager::enable_async_logging(true);
    coral::thread_pool pool(4);
    pool.parallel_for(0, 40, [](int i) {
        coral::log_manager::write("unit_logger", "msg_" + std::to_string(i));
    });
    coral::log_manager::enable_async_logging(false);
    CORAL_EXPECT_EQ(coral::file_object::read_all_lines(temp_dir + "/logs/unit_logger.log").size(), 40u);

    const std::string watch_dir = temp_dir + "/watched";
    coral::create_directories(watch_dir);
    std::atomic<int> created_events{0};
    coral::file_watcher watcher(watch_dir, std::chrono::milliseconds(20));
    watcher.start_async([&](const std::string&, coral::file_status st) {
        if (st == coral::file_status::created) ++created_events;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    coral::file_object::write_all_text(watch_dir + "/hello.txt", "world");
    for (int i = 0; i < 20 && created_events.load() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    watcher.stop();
    CORAL_EXPECT_EQ(created_events.load(), 1);
}

CORAL_TEST(system_io, alarm_sys_info_and_process_runner) {
    CORAL_EXPECT_THROWS(
        coral::run_with_timeout(std::chrono::milliseconds(25), []() {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            return 1;
        }),
        coral::timeout_error);

    CORAL_EXPECT_TRUE(coral::cpu_core_count() >= 1u);
    CORAL_EXPECT_TRUE(coral::total_memory_bytes() > 0u);
    const auto mem_stats = coral::query_memory_stats();
    CORAL_EXPECT_TRUE(mem_stats.total_physical_bytes > 0u);
    CORAL_EXPECT_TRUE(mem_stats.process_rss_bytes > 0u);
    CORAL_EXPECT_FALSE(coral::executable_path().empty());

    coral::signal_handler::reset();
    coral::signal_handler::install();
    std::atomic<int> hook_fires{0};
    coral::signal_handler::on_shutdown([&]() { ++hook_fires; });
    std::thread sig_trigger([]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::raise(SIGTERM);
    });
    coral::signal_handler::wait_for_shutdown();
    sig_trigger.join();
    CORAL_EXPECT_TRUE(coral::signal_handler::is_shutdown_requested());
    CORAL_EXPECT_EQ(hook_fires.load(), 1);
    coral::signal_handler::reset();

#if defined(CORAL_OS_WINDOWS)
    auto proc = coral::run_process("cmd.exe", {"/c", "echo", "coral_proc_ok"}, 3000);
#else
    auto proc = coral::run_process("echo", {"coral_proc_ok"}, 3000);
#endif
    CORAL_EXPECT_TRUE(proc.succeeded());
    CORAL_EXPECT_TRUE(coral::contains(proc.stdout_text, "coral_proc_ok"));
}

CORAL_TEST(system_io, large_file_seek64_streaming_hashes_and_staged_transfer) {
    const std::string temp_dir =
        (std::filesystem::temp_directory_path() / ("coral_lft_" + coral::uuid_v4())).generic_string();
    CORAL_EXPECT_TRUE(coral::create_directories(temp_dir));
    CORAL_DEFER({
        std::error_code ec;
        std::filesystem::remove_all(temp_dir, ec);
    });

    // 1. 64-bit file_seek64 / file_tell64 (>4 GiB offset past UINT32_MAX) & file_sync
    const std::string seek_file = temp_dir + "/seek64_probe.bin";
    {
        std::FILE* fp = std::fopen(seek_file.c_str(), "w+b");
        CORAL_EXPECT_TRUE(fp != nullptr);
        CORAL_DEFER(if (fp) std::fclose(fp));

        const char hdr[] = "CORAL64";
        CORAL_EXPECT_EQ(std::fwrite(hdr, 1, sizeof(hdr), fp), sizeof(hdr));
        CORAL_EXPECT_TRUE(coral::file_sync(fp));

        constexpr int64_t five_gib_offset = 5LL * 1024LL * 1024LL * 1024LL + 12345LL;
        CORAL_EXPECT_TRUE(coral::file_seek64(fp, five_gib_offset, SEEK_SET));
        CORAL_EXPECT_EQ(coral::file_tell64(fp), five_gib_offset);
        CORAL_EXPECT_TRUE(coral::file_seek64(fp, 0, SEEK_SET));
        CORAL_EXPECT_EQ(coral::file_tell64(fp), 0);
    }

    // 2. Streaming SHA-256 & CRC-32 across multi-MiB odd-sized chunks vs one-shot & file streaming
    constexpr size_t payload_len = 1200 * 1024 + 37; // ~1.2 MiB crossing 64B & 256 KiB boundaries
    std::vector<uint8_t> payload(payload_len);
    for (size_t i = 0; i < payload_len; ++i) {
        payload[i] = static_cast<uint8_t>((i * 131u + 17u) & 0xFFu);
    }

    const std::string expected_sha = coral::sha256_hex(payload.data(), payload.size());
    const uint32_t expected_crc = coral::crc32(payload.data(), payload.size());

    coral::sha256_hasher stream_sha;
    coral::crc32_hasher stream_crc;
    const size_t step_sizes[] = {1, 63, 64, 65, 4099, 262144, 131071};
    size_t cursor = 0;
    size_t step_idx = 0;
    while (cursor < payload.size()) {
        const size_t chunk = std::min(step_sizes[step_idx % 7], payload.size() - cursor);
        stream_sha.update(payload.data() + cursor, chunk);
        stream_crc.update(payload.data() + cursor, chunk);
        cursor += chunk;
        ++step_idx;
    }
    CORAL_EXPECT_EQ(stream_sha.finalize_hex(), expected_sha);
    CORAL_EXPECT_EQ(stream_crc.finalize(), expected_crc);

    const std::string src_file = temp_dir + "/source_payload.bin";
    coral::file_object::write_all_bytes(src_file, payload.data(), payload.size());
    int64_t computed_sz = 0;
    std::string computed_sha;
    uint32_t computed_crc = 0;
    CORAL_EXPECT_TRUE(coral::compute_file_hashes(src_file, computed_sz, computed_sha, computed_crc));
    CORAL_EXPECT_EQ(computed_sz, static_cast<int64_t>(payload.size()));
    CORAL_EXPECT_EQ(computed_sha, expected_sha);
    CORAL_EXPECT_EQ(computed_crc, expected_crc);
    CORAL_EXPECT_EQ(coral::file_object(src_file).sha256(), expected_sha);
    CORAL_EXPECT_EQ(coral::file_object(src_file).crc32(), expected_crc);

    // 3. 64-bit non-null-terminated HTTP redirect + 206 Partial Content (>10 GiB) header parser
    coral::transfer_header_meta_t hmeta;
    const std::string raw_redirect_cl = "Content-Length: 148\r\nTRAILING_GARBAGE_999";
    coral::parse_transfer_header_line("HTTP/1.1 302 Found\r\n", hmeta);
    coral::parse_transfer_header_line(std::string_view(raw_redirect_cl.data(), 21), hmeta);
    CORAL_EXPECT_EQ(hmeta.http_status, 302);
    CORAL_EXPECT_EQ(hmeta.content_length, 148);

    coral::parse_transfer_header_line("HTTP/1.1 206 Partial Content\r\n", hmeta);
    CORAL_EXPECT_EQ(hmeta.content_length, -1); // Redirect Content-Length cleared!
    coral::parse_transfer_header_line("Content-Range: bytes 5368709120-10737418239/10737418240\r\n", hmeta);
    coral::parse_transfer_header_line("Content-Length: 5368709120\r\n", hmeta);
    CORAL_EXPECT_EQ(hmeta.resolve_expected_total_size(5368709120LL), 10737418240LL);

    // 4A. Clean staged `.part` download: existing target stays untouched until atomic finalize
    const std::string clean_target = temp_dir + "/clean_target.bin";
    coral::file_object::write_all_text(clean_target, "previous_intact_version");
    {
        coral::staged_file_writer writer;
        CORAL_EXPECT_TRUE(writer.open(clean_target, true, true));
        CORAL_EXPECT_EQ(writer.initial_offset(), 0);
        CORAL_EXPECT_TRUE(writer.write(payload.data(), payload.size()));
        // Before finalize(), target must still hold previous content!
        CORAL_EXPECT_EQ(coral::file_object::read_all_text(clean_target), "previous_intact_version");

        coral::file_trans_options_t opts;
        opts.expected_sha256 = expected_sha;
        opts.check_crc32 = true;
        opts.expected_crc32 = expected_crc;
        coral::file_trans_result_t res;
        CORAL_EXPECT_TRUE(writer.finalize(static_cast<int64_t>(payload.size()), opts, res));
        CORAL_EXPECT_TRUE(res.success);
        CORAL_EXPECT_EQ(res.bytes_transferred, static_cast<int64_t>(payload.size()));
        CORAL_EXPECT_EQ(res.sha256, expected_sha);
        CORAL_EXPECT_EQ(res.crc32, expected_crc);
        CORAL_EXPECT_FALSE(coral::file_object(clean_target + ".part").exists());
        CORAL_EXPECT_EQ(coral::file_object(clean_target).sha256(), expected_sha);
    }

    // 4B. Interrupted `.part` download + 64-bit resume across sessions + full-file hash check
    const std::string resumed_target = temp_dir + "/resumed_target.bin";
    constexpr size_t split_offset = 700 * 1024 + 13;
    {
        coral::staged_file_writer attempt1;
        CORAL_EXPECT_TRUE(attempt1.open(resumed_target, true, true));
        CORAL_EXPECT_TRUE(attempt1.write(payload.data(), split_offset));
        CORAL_EXPECT_TRUE(attempt1.sync_and_close());
    }
    CORAL_EXPECT_FALSE(coral::file_object(resumed_target).exists());
    CORAL_EXPECT_EQ(coral::file_size(resumed_target + ".part"), static_cast<int64_t>(split_offset));
    {
        coral::staged_file_writer attempt2;
        CORAL_EXPECT_TRUE(attempt2.open(resumed_target, true, true));
        CORAL_EXPECT_EQ(attempt2.initial_offset(), static_cast<int64_t>(split_offset));

        coral::transfer_header_meta_t rmeta;
        coral::parse_transfer_header_line("HTTP/1.1 206 Partial Content\r\n", rmeta);
        CORAL_EXPECT_TRUE(attempt2.apply_response_headers(rmeta));
        CORAL_EXPECT_EQ(attempt2.attempt_offset(), static_cast<int64_t>(split_offset));

        CORAL_EXPECT_TRUE(attempt2.write(payload.data() + split_offset, payload.size() - split_offset));

        coral::file_trans_options_t opts;
        opts.expected_sha256 = expected_sha;
        opts.check_crc32 = true;
        opts.expected_crc32 = expected_crc;
        coral::file_trans_result_t res;
        CORAL_EXPECT_TRUE(attempt2.finalize(static_cast<int64_t>(payload.size()), opts, res));
        CORAL_EXPECT_TRUE(res.success);
        CORAL_EXPECT_EQ(res.resumed_from_offset, static_cast<int64_t>(split_offset));
        CORAL_EXPECT_EQ(res.sha256, expected_sha);
    }

    // 4C. Server ignores Range and replies HTTP 200 OK -> `.part` resets to offset 0 automatically
    const std::string fallback_target = temp_dir + "/fallback_200.bin";
    coral::file_object::write_all_bytes(fallback_target + ".part", payload.data(), 128 * 1024);
    {
        coral::staged_file_writer writer;
        CORAL_EXPECT_TRUE(writer.open(fallback_target, true, true));
        CORAL_EXPECT_EQ(writer.attempt_offset(), 128 * 1024);

        coral::transfer_header_meta_t meta200;
        coral::parse_transfer_header_line("HTTP/1.1 200 OK\r\n", meta200);
        CORAL_EXPECT_TRUE(writer.apply_response_headers(meta200));
        CORAL_EXPECT_EQ(writer.attempt_offset(), 0);
        CORAL_EXPECT_EQ(writer.current_size(), 0);

        CORAL_EXPECT_TRUE(writer.write(payload.data(), payload.size()));
        coral::file_trans_options_t opts;
        opts.expected_sha256 = expected_sha;
        coral::file_trans_result_t res;
        CORAL_EXPECT_TRUE(writer.finalize(static_cast<int64_t>(payload.size()), opts, res));
        CORAL_EXPECT_EQ(res.resumed_from_offset, 0);
        CORAL_EXPECT_EQ(coral::file_object(fallback_target).sha256(), expected_sha);
    }

    // 4D. Corrupted payload / SHA-256 mismatch deletes `.part` and preserves existing target file
    const std::string guarded_target = temp_dir + "/guarded_target.bin";
    coral::file_object::write_all_text(guarded_target, "golden_production_snapshot");
    {
        std::vector<uint8_t> bad_payload = payload;
        bad_payload[bad_payload.size() / 2] ^= 0xFFu;

        coral::staged_file_writer writer;
        CORAL_EXPECT_TRUE(writer.open(guarded_target, true, true));
        CORAL_EXPECT_TRUE(writer.write(bad_payload.data(), bad_payload.size()));

        coral::file_trans_options_t opts;
        opts.expected_sha256 = expected_sha;
        coral::file_trans_result_t res;
        CORAL_EXPECT_FALSE(writer.finalize(static_cast<int64_t>(bad_payload.size()), opts, res));
        CORAL_EXPECT_FALSE(res.success);
        CORAL_EXPECT_FALSE(coral::file_object(guarded_target + ".part").exists());
        CORAL_EXPECT_EQ(coral::file_object::read_all_text(guarded_target), "golden_production_snapshot");
    }

    // 5. End-to-end file_trans API check (local file:// transfer when libcurl is linked, or clean fallback)
    const std::string dl_dest = temp_dir + "/curl_dl_dest.bin";
    coral::file_trans_options_t trans_opts;
    trans_opts.expected_sha256 = expected_sha;
    trans_opts.check_crc32 = true;
    trans_opts.expected_crc32 = expected_crc;
    int64_t progress_max = 0;
    trans_opts.on_progress = [&](int64_t now_b, int64_t /*tot_b*/) {
        progress_max = std::max(progress_max, now_b);
        return true;
    };

    const std::string file_url =
        (src_file.size() >= 2 && src_file[1] == ':') ? ("file:///" + src_file) : ("file://" + src_file);
    const auto dl_res = coral::file_trans::download_large(file_url, dl_dest, trans_opts);
    if (coral::file_trans::is_curl_available()) {
        CORAL_EXPECT_TRUE(dl_res.success);
        CORAL_EXPECT_EQ(dl_res.bytes_transferred, static_cast<int64_t>(payload.size()));
        CORAL_EXPECT_EQ(dl_res.sha256, expected_sha);
        CORAL_EXPECT_EQ(coral::file_object(dl_dest).sha256(), expected_sha);
    } else {
        CORAL_EXPECT_FALSE(dl_res.success);
        CORAL_EXPECT_FALSE(dl_res.error_message.empty());
    }
}

#if CORAL_HAS_CURL
CORAL_TEST(system_io, live_libcurl_http_drop_resume_and_error_guard) {
    coral::ensure_socket_subsystem();

    const std::string temp_dir =
        (std::filesystem::temp_directory_path() / ("coral_curl_live_" + coral::uuid_v4())).generic_string();
    CORAL_EXPECT_TRUE(coral::create_directories(temp_dir));
    CORAL_DEFER({
        std::error_code ec;
        std::filesystem::remove_all(temp_dir, ec);
    });

    constexpr size_t large_len = 2560 * 1024 + 73; // ~2.5 MiB
    constexpr size_t drop_cut = 1111111;
    std::vector<uint8_t> blob(large_len);
    for (size_t i = 0; i < large_len; ++i) {
        blob[i] = static_cast<uint8_t>((i * 73u + 29u) & 0xFFu);
    }
    const std::string blob_sha = coral::sha256_hex(blob.data(), blob.size());
    const uint32_t blob_crc = coral::crc32(blob.data(), blob.size());

    coral::socket_t listen_fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CORAL_EXPECT_TRUE(listen_fd != coral::invalid_socket);
    coral::set_socket_reuseaddr(listen_fd, true);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    CORAL_EXPECT_EQ(::bind(listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);
    CORAL_EXPECT_EQ(::listen(listen_fd, 8), 0);

    sockaddr_in bound{};
#if defined(CORAL_OS_WINDOWS)
    int bound_len = sizeof(bound);
#else
    socklen_t bound_len = sizeof(bound);
#endif
    CORAL_EXPECT_EQ(::getsockname(listen_fd, reinterpret_cast<sockaddr*>(&bound), &bound_len), 0);
    const uint16_t port = ntohs(bound.sin_port);

    std::atomic<bool> stop_srv{false};
    std::atomic<int> flaky_hits{0};
    std::atomic<bool> saw_range_header{false};

    std::thread http_srv([&]() {
        while (!stop_srv.load()) {
            if (coral::poll_socket_read(listen_fd, 30) <= 0) {
                continue;
            }
            coral::socket_t cli = ::accept(listen_fd, nullptr, nullptr);
            if (cli == coral::invalid_socket) {
                continue;
            }
            CORAL_DEFER(coral::close_native_socket(cli));

            std::string req;
            char rbuf[4096];
            while (req.find("\r\n\r\n") == std::string::npos) {
                if (coral::poll_socket_read(cli, 1000) <= 0) break;
                const auto n = ::recv(cli, rbuf, sizeof(rbuf), 0);
                if (n <= 0) break;
                req.append(rbuf, static_cast<size_t>(n));
            }
            const size_t hdr_end = req.find("\r\n\r\n");
            if (hdr_end == std::string::npos) {
                continue;
            }

            if (coral::starts_with(req, "GET /status ")) {
                const std::string body = R"({"ok":true})";
                const std::string resp =
                    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                    std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
                coral::send_all(cli, resp.data(), resp.size());
            } else if (coral::starts_with(req, "POST /echo ")) {
                size_t content_len = 0;
                const size_t cl_pos = req.find("Content-Length:");
                if (cl_pos != std::string::npos) {
                    const size_t line_end = req.find("\r\n", cl_pos);
                    auto parsed = coral::try_parse_number<size_t>(
                        coral::trim_view(std::string_view(req).substr(cl_pos + 15, line_end - (cl_pos + 15))));
                    if (parsed) content_len = *parsed;
                }
                std::string body = req.substr(hdr_end + 4);
                while (body.size() < content_len) {
                    const auto n = ::recv(cli, rbuf, sizeof(rbuf), 0);
                    if (n <= 0) break;
                    body.append(rbuf, static_cast<size_t>(n));
                }
                const std::string resp =
                    "HTTP/1.1 201 Created\r\nContent-Type: application/json\r\nContent-Length: " +
                    std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
                coral::send_all(cli, resp.data(), resp.size());
            } else if (coral::starts_with(req, "GET /missing ")) {
                const std::string body = "NOT FOUND";
                const std::string resp =
                    "HTTP/1.1 404 Not Found\r\nContent-Length: " +
                    std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
                coral::send_all(cli, resp.data(), resp.size());
            } else if (coral::starts_with(req, "GET /flaky.bin ")) {
                const int hit = ++flaky_hits;
                const std::string expected_range = "Range: bytes=" + std::to_string(drop_cut) + "-";
                if (hit == 1) {
                    const std::string resp_hdr =
                        "HTTP/1.1 200 OK\r\nAccept-Ranges: bytes\r\nContent-Length: " +
                        std::to_string(blob.size()) + "\r\nConnection: close\r\n\r\n";
                    coral::send_all(cli, resp_hdr.data(), resp_hdr.size());
                    // Send partial bytes and abruptly close socket to simulate network drop!
                    coral::send_all(cli, blob.data(), drop_cut);
                } else if (coral::contains(req, expected_range)) {
                    saw_range_header.store(true);
                    const size_t rem = blob.size() - drop_cut;
                    const std::string resp_hdr =
                        "HTTP/1.1 206 Partial Content\r\n"
                        "Content-Range: bytes " + std::to_string(drop_cut) + "-" +
                        std::to_string(blob.size() - 1) + "/" + std::to_string(blob.size()) + "\r\n" +
                        "Content-Length: " + std::to_string(rem) + "\r\nConnection: close\r\n\r\n";
                    coral::send_all(cli, resp_hdr.data(), resp_hdr.size());
                    coral::send_all(cli, blob.data() + drop_cut, rem);
                }
            }
        }
    });
    CORAL_DEFER({
        stop_srv.store(true);
        coral::close_native_socket(listen_fd);
        if (http_srv.joinable()) http_srv.join();
    });

    const std::string base_url = "http://127.0.0.1:" + std::to_string(port);

    // 1. http_get & http_post
    const auto get_resp = coral::file_trans::http_get(base_url + "/status", 5);
    CORAL_EXPECT_EQ(get_resp.status_code, 200L);
    CORAL_EXPECT_EQ(get_resp.body, R"({"ok":true})");

    const std::string post_payload = R"({"msg":"hello_curl_64"})";
    const auto post_resp = coral::file_trans::http_post(base_url + "/echo", post_payload, "application/json", 5);
    CORAL_EXPECT_EQ(post_resp.status_code, 201L);
    CORAL_EXPECT_EQ(post_resp.body, post_payload);

    // 2. HTTP 404 must fail cleanly without clobbering existing file
    const std::string existing_path = temp_dir + "/keep_safe.bin";
    coral::file_object::write_all_text(existing_path, "do_not_overwrite");
    coral::file_trans_options_t err_opts;
    err_opts.max_retries = 0;
    const auto err_res = coral::file_trans::download_large(base_url + "/missing", existing_path, err_opts);
    CORAL_EXPECT_FALSE(err_res.success);
    CORAL_EXPECT_EQ(err_res.response_code, 404L);
    CORAL_EXPECT_EQ(coral::file_object::read_all_text(existing_path), "do_not_overwrite");

    // 3. Mid-stream TCP drop -> automatic backoff retry -> HTTP 206 Range resume -> SHA-256 + atomic rename
    const std::string out_flaky = temp_dir + "/flaky_downloaded.bin";
    coral::file_trans_options_t dl_opts;
    dl_opts.max_retries = 3;
    dl_opts.retry_backoff_ms = 20;
    dl_opts.expected_sha256 = blob_sha;
    dl_opts.check_crc32 = true;
    dl_opts.expected_crc32 = blob_crc;

    const auto flaky_res = coral::file_trans::download_large(base_url + "/flaky.bin", out_flaky, dl_opts);
    CORAL_EXPECT_TRUE(flaky_res.success);
    CORAL_EXPECT_EQ(flaky_res.attempts_used, 2);
    CORAL_EXPECT_TRUE(saw_range_header.load());
    CORAL_EXPECT_EQ(flaky_res.bytes_transferred, static_cast<int64_t>(blob.size()));
    CORAL_EXPECT_EQ(flaky_res.sha256, blob_sha);
    CORAL_EXPECT_EQ(flaky_res.crc32, blob_crc);
    CORAL_EXPECT_FALSE(coral::file_object(out_flaky + ".part").exists());
    CORAL_EXPECT_EQ(coral::file_object(out_flaky).sha256(), blob_sha);
}
#endif
