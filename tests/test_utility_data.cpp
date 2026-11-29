#include "test_framework.h"
#include <coral/coral.h>

CORAL_TEST(utility_data, string_and_numeric_utilities) {
    CORAL_EXPECT_EQ(coral::trim_string("  \t hello   world \r\n "), "hello   world");
    CORAL_EXPECT_FALSE(coral::is_string_number(""));
    CORAL_EXPECT_TRUE(coral::is_string_number("20261129"));

    CORAL_EXPECT_TRUE(coral::starts_with("coral_library", "coral"));
    CORAL_EXPECT_TRUE(coral::ends_with("coral_library", "library"));
    CORAL_EXPECT_TRUE(coral::equals_ignore_case("CoRaL", "coral"));
    CORAL_EXPECT_TRUE(coral::wildcard_match("*.log.*", "server.log.2026"));
    CORAL_EXPECT_EQ(coral::replace_all("a--b--c", "--", "/"), "a/b/c");
    CORAL_EXPECT_EQ(coral::pad_left("42", 5, '0'), "00042");

    const std::string big(1500, 'X');
    const std::string formatted = coral::format_string("[%s:%d]", big.c_str(), 99);
    CORAL_EXPECT_EQ(formatted.size(), 1505u);

    int parsed_int = 0;
    CORAL_EXPECT_TRUE(coral::string_to_number(" -98765 ", parsed_int));
    CORAL_EXPECT_EQ(parsed_int, -98765);
    CORAL_EXPECT_FALSE(coral::try_parse_number<int>("123abc").has_value());
}

CORAL_TEST(utility_data, encoding_checksums_and_sha256) {
    const std::string raw_url = "key=한글&v=100%";
    const std::string enc_url = coral::url_encode(raw_url);
    CORAL_EXPECT_EQ(coral::url_decode(enc_url), raw_url);

    const std::string b64 = coral::base64_encode("Coral C++17 Common Library!");
    CORAL_EXPECT_EQ(coral::base64_decode_string(b64), "Coral C++17 Common Library!");

    const auto bytes = coral::hex_decode("48656c6c6f");
    CORAL_EXPECT_EQ(std::string(bytes.begin(), bytes.end()), "Hello");

    CORAL_EXPECT_EQ(coral::crc32("123456789"), 0xCBF43926u);
    CORAL_EXPECT_EQ(
        coral::sha256_hex("abc"),
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

CORAL_TEST(utility_data, datetime_stopwatch_ids_cli_and_stats) {
    coral::elapsed_time et;
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    const double ms = et.msec();
    const double us = et.usec();
    CORAL_EXPECT_TRUE(ms >= 10.0);
    CORAL_EXPECT_NEAR(us / ms, 1000.0, 150.0);

    coral::random rng(10, 20);
    rng.set_range(5, 10);
    const int rv = rng.exec_number_generate();
    CORAL_EXPECT_TRUE(rv >= 5 && rv < 10);

    const std::string uuid = coral::uuid_v4();
    CORAL_EXPECT_EQ(uuid.size(), 36u);
    CORAL_EXPECT_EQ(uuid[14], '4');

    coral::snowflake_generator sf(7);
    const uint64_t id1 = sf.next_id();
    const uint64_t id2 = sf.next_id();
    CORAL_EXPECT_TRUE(id2 > id1);

    const std::vector<double> data{10.0, 2.0, 38.0, 23.0, 38.0, 23.0, 21.0};
    double sum = 0, mean = 0, var = 0;
    coral::mean_var(data, sum, mean, var);
    CORAL_EXPECT_NEAR(sum, 155.0, 1e-9);
    CORAL_EXPECT_NEAR(mean, 155.0 / 7.0, 1e-9);
    CORAL_EXPECT_EQ(coral::median(data), 23.0);

    coral::mean_var(std::vector<double>{42.0}, sum, mean, var);
    CORAL_EXPECT_EQ(var, 0.0);

    coral::cli_parser cli("demo", "Test CLI");
    cli.add_flag("v", "verbose", "Verbose output")
       .add_option("p", "port", "Server port", "8080", false);
    cli.parse(std::vector<std::string>{"-v", "--port=9090", "input.dat"});
    CORAL_EXPECT_TRUE(cli.get_bool("verbose"));
    CORAL_EXPECT_EQ(cli.get_int("port"), 9090);
    CORAL_EXPECT_EQ(cli.positional_args().size(), 1u);
}

CORAL_TEST(utility_data, json_csv_lru_and_compression) {
    const std::string raw_json = R"({
        "service": "coral",
        "port": 8443,
        "active": true,
        "tags": ["core", "c++17"],
        "greeting": "\uac00\ub098\ub2e4"
    })";
    auto j = coral::json::parse(raw_json);
    CORAL_EXPECT_EQ(j["service"].as_string(), "coral");
    CORAL_EXPECT_EQ(j["port"].as_int(), 8443);
    CORAL_EXPECT_TRUE(j["active"].as_bool());
    CORAL_EXPECT_EQ(j["tags"][1].as_string(), "c++17");
    CORAL_EXPECT_EQ(j["greeting"].as_string(), "가나다");

    auto reparsed = coral::json::parse(j.dump(2));
    CORAL_EXPECT_EQ(reparsed, j);

    const std::string csv_src = "id,name,note\n1,\"Ahn, Seadog\",\"Line1\nLine2\"\n2,Coral,\"Say \"\"Hi\"\"\"\n";
    auto csv = coral::csv_document::parse(csv_src);
    CORAL_EXPECT_EQ(csv.row_count(), 2u);
    CORAL_EXPECT_EQ(csv.cell(0, "name"), "Ahn, Seadog");
    CORAL_EXPECT_EQ(csv.cell(1, "note"), "Say \"Hi\"");
    const auto ds = csv.to_dataset();
    CORAL_EXPECT_EQ(ds.col_name_pos("note"), 2);

    coral::lru_cache<std::string, int> cache(2, std::chrono::milliseconds(40));
    cache.put("a", 1);
    cache.put("b", 2);
    CORAL_EXPECT_EQ(cache.get("a").value_or(-1), 1);
    cache.put("c", 3);
    CORAL_EXPECT_FALSE(cache.get("b").has_value());
    CORAL_EXPECT_EQ(cache.get("c").value_or(-1), 3);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    CORAL_EXPECT_FALSE(cache.get("a").has_value());

#if CORAL_HAS_ZLIB
    const std::string payload(16384, 'Z');
    const auto gz = coral::gzip_compress(payload.data(), payload.size());
    CORAL_EXPECT_TRUE(gz.size() < payload.size());
    const auto unz = coral::gzip_decompress(gz.data(), gz.size());
    CORAL_EXPECT_EQ(std::string(unz.begin(), unz.end()), payload);

    const std::string comp_dir =
        (std::filesystem::temp_directory_path() / ("coral_gz_" + coral::uuid_v4())).generic_string();
    CORAL_EXPECT_TRUE(coral::create_directories(comp_dir));
    CORAL_DEFER({
        std::error_code ec;
        std::filesystem::remove_all(comp_dir, ec);
    });
    const std::string gz_path = comp_dir + "/sample.txt.gz";
    coral::file_object::write_all_bytes(gz_path, gz.data(), gz.size());
    std::string out_gz_file;
    CORAL_EXPECT_TRUE(coral::uncompress(gz_path, out_gz_file));
    CORAL_EXPECT_EQ(coral::file_object::read_all_text(out_gz_file), payload);
#endif

#if CORAL_HAS_BZIP2
    const std::string bz_payload(65536, 'B'); // Exercises BZ_OUTBUFF_FULL buffer growth on decompression
    const auto bz = coral::bz2_compress(bz_payload.data(), bz_payload.size());
    CORAL_EXPECT_TRUE(bz.size() < bz_payload.size());
    const auto unbz = coral::bz2_decompress(bz.data(), bz.size());
    CORAL_EXPECT_EQ(std::string(unbz.begin(), unbz.end()), bz_payload);

    const std::string bz_dir =
        (std::filesystem::temp_directory_path() / ("coral_bz2_" + coral::uuid_v4())).generic_string();
    CORAL_EXPECT_TRUE(coral::create_directories(bz_dir));
    CORAL_DEFER({
        std::error_code ec;
        std::filesystem::remove_all(bz_dir, ec);
    });
    const std::string bz_path = bz_dir + "/archive.dat.bz2";
    coral::file_object::write_all_bytes(bz_path, bz.data(), bz.size());
    std::string out_bz_file;
    CORAL_EXPECT_TRUE(coral::uncompress(bz_path, out_bz_file));
    CORAL_EXPECT_EQ(coral::file_object::read_all_text(out_bz_file), bz_payload);
#endif
}
