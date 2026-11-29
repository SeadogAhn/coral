/*!
    \file       file_trans.cpp
    \brief      Large-file safe, resumable, integrity-verified FTP/FTPS/SFTP & HTTP(S) implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "file_trans.h"

#include "config.h"
#include "log_manager.h"
#include "platform.h"
#include "scope_guard.h"
#include "utility.h"

#if CORAL_HAS_CURL
    #include <curl/curl.h>
#endif

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>

namespace coral {

namespace {

namespace fs = std::filesystem;

constexpr size_t min_io_buffer_bytes = 16 * 1024;
constexpr size_t max_io_buffer_bytes = 4 * 1024 * 1024;

inline char ascii_lower(char ch) noexcept {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
}

std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool starts_with_ci(std::string_view sv, std::string_view prefix) noexcept {
    if (sv.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (ascii_lower(sv[i]) != ascii_lower(prefix[i])) {
            return false;
        }
    }
    return true;
}

bool equals_ci(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) {
            return false;
        }
    }
    return true;
}

bool contains_ci(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty()) {
        return true;
    }
    if (haystack.size() < needle.size()) {
        return false;
    }
    const size_t limit = haystack.size() - needle.size();
    for (size_t i = 0; i <= limit; ++i) {
        if (starts_with_ci(haystack.substr(i), needle)) {
            return true;
        }
    }
    return false;
}

bool parse_int64_sv(std::string_view sv, int64_t& out_val) noexcept {
    sv = trim_sv(sv);
    if (sv.empty()) {
        return false;
    }
    int64_t parsed = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), parsed);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
        return false;
    }
    out_val = parsed;
    return true;
}

std::string build_ftp_url(const ftp_info_t& info) {
    std::string scheme = "ftp://";
    std::string host_part = info.host;
    const size_t scheme_pos = info.host.find("://");
    if (scheme_pos != std::string::npos) {
        scheme = info.host.substr(0, scheme_pos + 3);
        host_part = info.host.substr(scheme_pos + 3);
    }

    std::string remote_dir = info.remote_path;
    if (!remote_dir.empty() && remote_dir.front() != '/') {
        remote_dir.insert(remote_dir.begin(), '/');
    }
    if (!remote_dir.empty() && remote_dir.back() != '/') {
        remote_dir.push_back('/');
    } else if (remote_dir.empty()) {
        remote_dir = "/";
    }

    std::ostringstream url;
    url << scheme;
    if (!info.user.empty()) {
        url << url_encode(info.user);
        if (!info.password.empty()) {
            url << ':' << url_encode(info.password);
        }
        url << '@';
    }
    url << host_part << remote_dir << info.remote_file;
    return url.str();
}

std::string join_local_path(const ftp_info_t& info) {
    if (info.local_path.empty()) {
        return info.local_file;
    }
    const char last = info.local_path.back();
    if (last == '/' || last == '\\') {
        return info.local_path + info.local_file;
    }
    return info.local_path + "/" + info.local_file;
}

#if CORAL_HAS_CURL

std::string extract_url_scheme(std::string_view url) {
    const size_t pos = url.find("://");
    if (pos == std::string_view::npos) {
        return {};
    }
    std::string scheme(url.substr(0, pos));
    for (char& ch : scheme) {
        ch = ascii_lower(ch);
    }
    return scheme;
}

std::string extract_url_path(std::string_view url) {
    const size_t scheme_pos = url.find("://");
    const size_t host_start = (scheme_pos == std::string_view::npos) ? 0 : (scheme_pos + 3);
    const size_t slash_pos = url.find('/', host_start);
    if (slash_pos == std::string_view::npos) {
        return "/";
    }
    return std::string(url.substr(slash_pos));
}

void sleep_retry_backoff(int attempt_index, int base_backoff_ms) {
    if (attempt_index <= 0 || base_backoff_ms <= 0) {
        return;
    }
    const int shift = std::min(attempt_index - 1, 5);
    const int delay_ms = std::min(30000, base_backoff_ms * (1 << shift));
    std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
}

void apply_common_curl_options(CURL* curl, const file_trans_options_t& opts) {
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_VERBOSE, opts.verbose);

    if (opts.connect_timeout_sec > 0) {
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, opts.connect_timeout_sec);
    }
    if (opts.low_speed_time_sec > 0 && opts.low_speed_limit_bps > 0) {
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, opts.low_speed_time_sec);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, opts.low_speed_limit_bps);
    }
    if (opts.ftp_response_timeout_sec > 0) {
        curl_easy_setopt(curl, CURLOPT_FTP_RESPONSE_TIMEOUT, opts.ftp_response_timeout_sec);
    }
    if (opts.tcp_keepidle_sec > 0) {
        curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
        curl_easy_setopt(curl, CURLOPT_TCP_KEEPIDLE, opts.tcp_keepidle_sec);
        if (opts.tcp_keepintvl_sec > 0) {
            curl_easy_setopt(curl, CURLOPT_TCP_KEEPINTVL, opts.tcp_keepintvl_sec);
        }
    }

    const long clamped_buf = static_cast<long>(
        std::clamp<size_t>(opts.buffer_size, 16 * 1024, 512 * 1024));
    curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, clamped_buf);
#if defined(LIBCURL_VERSION_NUM) && (LIBCURL_VERSION_NUM >= 0x073e00)
    curl_easy_setopt(curl, CURLOPT_UPLOAD_BUFFERSIZE, clamped_buf);
#endif

    if (opts.max_send_speed_bps > 0) {
        curl_easy_setopt(curl, CURLOPT_MAX_SEND_SPEED_LARGE,
                         static_cast<curl_off_t>(opts.max_send_speed_bps));
    }
    if (opts.max_recv_speed_bps > 0) {
        curl_easy_setopt(curl, CURLOPT_MAX_RECV_SPEED_LARGE,
                         static_cast<curl_off_t>(opts.max_recv_speed_bps));
    }

    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, opts.verify_ssl_peer ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, opts.verify_ssl_peer ? 2L : 0L);
}

size_t header_capture_cb(char* buffer, size_t size, size_t nitems, void* userdata) {
    const size_t total = size * nitems;
    auto* meta = static_cast<transfer_header_meta_t*>(userdata);
    if (meta && buffer && total > 0) {
        parse_transfer_header_line(std::string_view(buffer, total), *meta);
    }
    return total;
}

size_t discard_body_cb(void* /*ptr*/, size_t size, size_t nmemb, void* /*stream*/) {
    return size * nmemb;
}

size_t write_string_body_cb(void* buffer, size_t size, size_t nmemb, void* stream) {
    const size_t total = size * nmemb;
    auto* out_str = static_cast<std::string*>(stream);
    if (out_str && buffer && total > 0) {
        out_str->append(static_cast<const char*>(buffer), total);
    }
    return total;
}

struct upload_stream_ctx_t {
    std::FILE* fp = nullptr;
    int64_t total_file_size = 0;
    int64_t base_offset = 0;
    int64_t bytes_sent_in_attempt = 0;
    bool read_io_error = false;
    bool unexpected_eof = false;
};

size_t upload_read_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<upload_stream_ctx_t*>(userdata);
    if (!ctx || !ctx->fp) {
        return CURL_READFUNC_ABORT;
    }
    const size_t requested = size * nmemb;
    if (requested == 0) {
        return 0;
    }
    const size_t got = std::fread(ptr, 1, requested, ctx->fp);
    if (std::ferror(ctx->fp)) {
        ctx->read_io_error = true;
        return CURL_READFUNC_ABORT;
    }
    ctx->bytes_sent_in_attempt += static_cast<int64_t>(got);
    if (got == 0 && std::feof(ctx->fp)) {
        const int64_t expected_remaining = ctx->total_file_size - ctx->base_offset;
        if (ctx->bytes_sent_in_attempt != expected_remaining) {
            // Local file shrank/truncated mid-transfer; abort rather than silently uploading truncated data
            ctx->unexpected_eof = true;
            return CURL_READFUNC_ABORT;
        }
    }
    return got;
}

int upload_seek_cb(void* userdata, curl_off_t offset, int origin) {
    auto* ctx = static_cast<upload_stream_ctx_t*>(userdata);
    if (!ctx || !ctx->fp) {
        return CURL_SEEKFUNC_FAIL;
    }
    int64_t target_offset = static_cast<int64_t>(offset);
    if (origin == SEEK_SET) {
        target_offset += ctx->base_offset;
    }
    if (!file_seek64(ctx->fp, target_offset, origin)) {
        return CURL_SEEKFUNC_FAIL;
    }
    const int64_t pos = file_tell64(ctx->fp);
    if (pos >= ctx->base_offset) {
        ctx->bytes_sent_in_attempt = pos - ctx->base_offset;
    }
    return CURL_SEEKFUNC_OK;
}

struct download_stream_ctx_t {
    staged_file_writer* writer = nullptr;
    transfer_header_meta_t* headers = nullptr;
    bool headers_checked = false;
};

size_t download_write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    const size_t total = size * nmemb;
    auto* ctx = static_cast<download_stream_ctx_t*>(userdata);
    if (!ctx || !ctx->writer) {
        return 0;
    }
    if (!ctx->headers_checked && ctx->headers) {
        ctx->headers_checked = true;
        if (!ctx->writer->apply_response_headers(*ctx->headers)) {
            return 0;
        }
    }
    if (!ctx->writer->write(ptr, total)) {
        return 0; // Signals CURLE_WRITE_ERROR immediately (e.g., disk full)
    }
    return total;
}

struct progress_bridge_ctx_t {
    const transfer_progress_fn* fn = nullptr;
    const int64_t* base_offset_ptr = nullptr;
    int64_t fixed_base_offset = 0;
    int64_t known_total_bytes = 0;
    bool upload_mode = false;
    bool cancelled = false;
};

#if defined(LIBCURL_VERSION_NUM) && (LIBCURL_VERSION_NUM >= 0x072000)
int xfer_progress_cb(void* clientp,
                     curl_off_t dltotal,
                     curl_off_t dlnow,
                     curl_off_t ultotal,
                     curl_off_t ulnow) {
    auto* pctx = static_cast<progress_bridge_ctx_t*>(clientp);
    if (!pctx || !pctx->fn || !(*pctx->fn)) {
        return 0;
    }
    const int64_t base = pctx->base_offset_ptr ? (*pctx->base_offset_ptr) : pctx->fixed_base_offset;
    const int64_t now_bytes = base + static_cast<int64_t>(pctx->upload_mode ? ulnow : dlnow);
    int64_t total_bytes = pctx->known_total_bytes;
    if (total_bytes <= 0) {
        const int64_t raw_tot = static_cast<int64_t>(pctx->upload_mode ? ultotal : dltotal);
        total_bytes = (raw_tot > 0) ? (base + raw_tot) : 0;
    }
    if (!(*pctx->fn)(now_bytes, total_bytes)) {
        pctx->cancelled = true;
        return 1; // Triggers CURLE_ABORTED_BY_CALLBACK
    }
    return 0;
}
#endif

bool query_remote_file_size(const std::string& url,
                            const file_trans_options_t& opts,
                            int64_t& out_size) {
    out_size = -1;
    CURL* curl = curl_easy_init();
    if (!curl) {
        return false;
    }
    CORAL_DEFER(curl_easy_cleanup(curl));

    transfer_header_meta_t meta;
    apply_common_curl_options(curl, opts);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_HEADER, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_capture_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &meta);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discard_body_cb);

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        return false;
    }

    long resp_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp_code);
    if (resp_code >= 400) {
        return false;
    }

#if defined(LIBCURL_VERSION_NUM) && (LIBCURL_VERSION_NUM >= 0x073700)
    curl_off_t curl_len = -1;
    if (curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &curl_len) == CURLE_OK && curl_len >= 0) {
        out_size = static_cast<int64_t>(curl_len);
        return true;
    }
#endif
    if (meta.content_length >= 0) {
        out_size = meta.content_length;
        return true;
    }
    return false;
}

bool rename_remote_staged_file(const std::string& final_url,
                               const std::string& scheme,
                               const file_trans_options_t& opts,
                               std::string& out_error) {
    CURL* curl = curl_easy_init();
    if (!curl) {
        out_error = "curl_easy_init failed during remote atomic rename";
        return false;
    }
    CORAL_DEFER(curl_easy_cleanup(curl));

    apply_common_curl_options(curl, opts);
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discard_body_cb);

    struct curl_slist* cmds = nullptr;
    CORAL_DEFER(if (cmds) curl_slist_free_all(cmds));

    if (scheme == "sftp") {
        const std::string final_path = url_decode(extract_url_path(final_url));
        const std::string part_path = final_path + ".part";
        const std::string rm_cmd = "*rm \"" + final_path + "\"";
        const std::string mv_cmd = "rename \"" + part_path + "\" \"" + final_path + "\"";
        cmds = curl_slist_append(cmds, rm_cmd.c_str());
        cmds = curl_slist_append(cmds, mv_cmd.c_str());
        curl_easy_setopt(curl, CURLOPT_URL, final_url.c_str());
        curl_easy_setopt(curl, CURLOPT_QUOTE, cmds);
    } else {
        // Set URL to parent directory (ending with '/') so libcurl CWDs into the target folder
        // first, then run DELE + RNFR + RNTO in CURLOPT_POSTQUOTE.
        const size_t scheme_pos = final_url.find("://");
        const size_t host_start = (scheme_pos == std::string::npos) ? 0 : (scheme_pos + 3);
        const size_t last_slash = final_url.find_last_of('/');
        std::string dir_url = final_url;
        std::string raw_name;
        if (last_slash != std::string::npos && last_slash >= host_start) {
            dir_url = final_url.substr(0, last_slash + 1);
            raw_name = final_url.substr(last_slash + 1);
        }
        const std::string final_name = url_decode(raw_name);
        const std::string part_name = final_name + ".part";
        const std::string dele_cmd = "*DELE " + final_name;
        const std::string rnfr_cmd = "RNFR " + part_name;
        const std::string rnto_cmd = "RNTO " + final_name;
        cmds = curl_slist_append(cmds, dele_cmd.c_str());
        cmds = curl_slist_append(cmds, rnfr_cmd.c_str());
        cmds = curl_slist_append(cmds, rnto_cmd.c_str());
        curl_easy_setopt(curl, CURLOPT_URL, dir_url.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTQUOTE, cmds);
    }

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        out_error = std::string("Remote atomic rename (.part -> final) failed: ") + curl_easy_strerror(rc);
        return false;
    }
    return true;
}

#endif // CORAL_HAS_CURL

} // namespace

// =============================================================================
// 64-bit Header Metadata & Safe Non-Null-Terminated Line Parser
// =============================================================================
int64_t transfer_header_meta_t::resolve_expected_total_size(int64_t resume_offset) const noexcept {
    if (content_range_total >= 0) {
        return content_range_total;
    }
    if (http_status == 206 && content_length >= 0) {
        const int64_t base = (content_range_start >= 0) ? content_range_start : resume_offset;
        return base + content_length;
    }
    if (http_status == 200 && content_length >= 0) {
        return content_length;
    }
    if (http_status == 0 && content_length >= 0 && resume_offset == 0) {
        return content_length;
    }
    return -1;
}

void parse_transfer_header_line(std::string_view raw_line, transfer_header_meta_t& meta) noexcept {
    const std::string_view line = trim_sv(raw_line);
    if (line.empty()) {
        return;
    }

    if (starts_with_ci(line, "http/")) {
        const size_t sp = line.find(' ');
        if (sp != std::string_view::npos) {
            std::string_view rest = trim_sv(line.substr(sp + 1));
            const size_t sp2 = rest.find(' ');
            const std::string_view code_sv = (sp2 == std::string_view::npos) ? rest : rest.substr(0, sp2);
            int64_t code_val = 0;
            if (parse_int64_sv(code_sv, code_val) && code_val >= 200 && code_val <= 599) {
                // Reset per-hop headers so 301/302 redirect headers never pollute final 200/206 metadata
                meta.http_status = static_cast<int>(code_val);
                meta.content_length = -1;
                meta.content_range_start = -1;
                meta.content_range_total = -1;
            }
        }
        return;
    }

    if (starts_with_ci(line, "content-length:")) {
        int64_t len_val = -1;
        if (parse_int64_sv(line.substr(15), len_val) && len_val >= 0) {
            meta.content_length = len_val;
        }
        return;
    }

    if (starts_with_ci(line, "content-range:")) {
        std::string_view val = trim_sv(line.substr(14));
        if (starts_with_ci(val, "bytes")) {
            val = trim_sv(val.substr(5));
        }
        const size_t slash_pos = val.find('/');
        if (slash_pos != std::string_view::npos) {
            const std::string_view range_part = trim_sv(val.substr(0, slash_pos));
            const std::string_view total_part = trim_sv(val.substr(slash_pos + 1));
            if (total_part != "*") {
                int64_t total_val = -1;
                if (parse_int64_sv(total_part, total_val) && total_val >= 0) {
                    meta.content_range_total = total_val;
                }
            }
            const size_t dash_pos = range_part.find('-');
            if (dash_pos != std::string_view::npos) {
                int64_t start_val = -1;
                if (parse_int64_sv(range_part.substr(0, dash_pos), start_val) && start_val >= 0) {
                    meta.content_range_start = start_val;
                }
            }
        }
        return;
    }

    if (starts_with_ci(line, "accept-ranges:")) {
        const std::string_view val = trim_sv(line.substr(14));
        meta.accept_byte_ranges = contains_ci(val, "bytes") && !equals_ci(val, "none");
    }
}

// =============================================================================
// staged_file_writer Implementation (.part staging + 64-bit resume + fsync + SHA-256)
// =============================================================================
staged_file_writer::~staged_file_writer() noexcept {
    if (fp_) {
        std::fflush(fp_);
        std::fclose(fp_);
        fp_ = nullptr;
    }
}

bool staged_file_writer::open_handle(bool append_existing) {
    if (fp_) {
        std::fclose(fp_);
        fp_ = nullptr;
    }

    const char* mode = append_existing ? "ab" : "wb";
    fp_ = std::fopen(working_path_.c_str(), mode);
    if (!fp_) {
        return false;
    }

    if (!stdio_buf_.empty()) {
        std::setvbuf(fp_, stdio_buf_.data(), _IOFBF, stdio_buf_.size());
    }

    if (append_existing) {
        if (!file_seek64(fp_, 0, SEEK_END)) {
            std::fclose(fp_);
            fp_ = nullptr;
            return false;
        }
        const int64_t end_pos = file_tell64(fp_);
        if (end_pos < 0) {
            std::fclose(fp_);
            fp_ = nullptr;
            return false;
        }
        attempt_offset_ = end_pos;
        bytes_written_ = end_pos;
        hashed_from_zero_ = false;
    } else {
        attempt_offset_ = 0;
        bytes_written_ = 0;
        hashed_from_zero_ = true;
        sha256_in_flight_.reset();
        crc32_in_flight_.reset();
    }

    headers_applied_ = false;
    write_error_ = false;
    return true;
}

bool staged_file_writer::open(const std::string& target_path,
                              bool atomic_staging,
                              bool enable_resume,
                              size_t io_buffer_size,
                              bool create_dirs) {
    if (target_path.empty()) {
        return false;
    }

    target_path_ = target_path;
    atomic_staging_ = atomic_staging;
    working_path_ = atomic_staging ? (target_path + ".part") : target_path;

    const size_t clamped_buf = std::clamp(io_buffer_size, min_io_buffer_bytes, max_io_buffer_bytes);
    stdio_buf_.assign(clamped_buf, '\0');

    if (create_dirs) {
        const fs::path parent = fs::path(target_path_).parent_path();
        if (!parent.empty()) {
            std::error_code ec;
            fs::create_directories(parent, ec);
        }
    }

    int64_t existing_bytes = 0;
    if (enable_resume) {
        std::error_code ec;
        if (fs::exists(working_path_, ec) && !ec) {
            const auto raw_sz = fs::file_size(working_path_, ec);
            if (!ec && raw_sz > 0) {
                existing_bytes = static_cast<int64_t>(raw_sz);
            }
        }
    }

    if (!open_handle(existing_bytes > 0)) {
        return false;
    }
    initial_offset_ = attempt_offset_;
    return true;
}

bool staged_file_writer::reset_to_zero() {
    initial_offset_ = 0;
    return open_handle(false);
}

bool staged_file_writer::apply_response_headers(const transfer_header_meta_t& meta) {
    headers_applied_ = true;
    if (attempt_offset_ > 0) {
        // If we requested a byte range (`resume_offset > 0`), yet an HTTP server ignored Range
        // and answered `200 OK` (or `206` starting at byte 0), reopen `.part` with `"wb"` at 0
        // so we never append duplicate head bytes onto an existing partial file!
        if (meta.http_status == 200 || (meta.http_status == 206 && meta.content_range_start == 0)) {
            return reset_to_zero();
        }
    }
    return true;
}

bool staged_file_writer::write(const void* data, size_t len) {
    if (!fp_ || write_error_) {
        return false;
    }
    if (len == 0) {
        return true;
    }
    if (!data) {
        write_error_ = true;
        return false;
    }

    const size_t written = std::fwrite(data, 1, len, fp_);
    if (written != len || std::ferror(fp_)) {
        write_error_ = true;
        return false;
    }

    bytes_written_ += static_cast<int64_t>(written);
    if (hashed_from_zero_) {
        sha256_in_flight_.update(data, written);
        crc32_in_flight_.update(data, written);
    }
    return true;
}

bool staged_file_writer::sync_and_close() noexcept {
    if (!fp_) {
        return !write_error_;
    }
    const bool synced = file_sync(fp_);
    const int close_rc = std::fclose(fp_);
    fp_ = nullptr;
    if (!synced || close_rc != 0) {
        write_error_ = true;
        return false;
    }
    return !write_error_;
}

void staged_file_writer::abort_and_remove_staging() noexcept {
    if (fp_) {
        std::fclose(fp_);
        fp_ = nullptr;
    }
    if (atomic_staging_ && !working_path_.empty()) {
        std::error_code ec;
        fs::remove(working_path_, ec);
    }
}

bool staged_file_writer::finalize(int64_t expected_total_size,
                                  const file_trans_options_t& options,
                                  file_trans_result_t& out_result) {
    if (!sync_and_close()) {
        out_result.success = false;
        out_result.error_message = "Disk flush/fsync failed while finalizing staged file: " + working_path_;
        return false;
    }

    std::error_code ec;
    const auto raw_disk_sz = fs::file_size(working_path_, ec);
    if (ec) {
        out_result.success = false;
        out_result.error_message = "Failed to stat staged file on disk: " + working_path_;
        return false;
    }

    const int64_t disk_size = static_cast<int64_t>(raw_disk_sz);
    out_result.bytes_transferred = disk_size;
    out_result.resumed_from_offset = initial_offset_;

    if (options.verify_size && expected_total_size >= 0 && disk_size != expected_total_size) {
        out_result.success = false;
        out_result.error_message =
            "Transferred file size mismatch (expected " + std::to_string(expected_total_size) +
            " bytes, got " + std::to_string(disk_size) + " bytes)";
        abort_and_remove_staging();
        return false;
    }

    const std::string_view expected_sha = trim_sv(options.expected_sha256);
    const bool need_hashes = options.compute_checksums || !expected_sha.empty() || options.check_crc32;
    if (need_hashes) {
        if (hashed_from_zero_ && disk_size == bytes_written_) {
            out_result.sha256 = sha256_in_flight_.finalize_hex();
            out_result.crc32 = crc32_in_flight_.finalize();
        } else {
            int64_t hashed_size = 0;
            if (!compute_file_hashes(working_path_, hashed_size, out_result.sha256, out_result.crc32) ||
                hashed_size != disk_size) {
                out_result.success = false;
                out_result.error_message = "Failed to stream integrity hashes for staged file: " + working_path_;
                return false;
            }
        }

        if (!expected_sha.empty() && !equals_ci(out_result.sha256, expected_sha)) {
            out_result.success = false;
            out_result.error_message =
                "SHA-256 integrity mismatch (expected " + std::string(expected_sha) +
                ", got " + out_result.sha256 + ")";
            abort_and_remove_staging();
            return false;
        }

        if (options.check_crc32 && out_result.crc32 != options.expected_crc32) {
            out_result.success = false;
            out_result.error_message =
                "CRC-32 integrity mismatch (expected " + std::to_string(options.expected_crc32) +
                ", got " + std::to_string(out_result.crc32) + ")";
            abort_and_remove_staging();
            return false;
        }
    }

    if (atomic_staging_ && working_path_ != target_path_) {
        fs::rename(working_path_, target_path_, ec);
        if (ec) {
            fs::remove(target_path_, ec);
            ec.clear();
            fs::rename(working_path_, target_path_, ec);
            if (ec) {
                out_result.success = false;
                out_result.error_message =
                    "Atomic rename failed (" + working_path_ + " -> " + target_path_ + "): " + ec.message();
                return false;
            }
        }
    }

    out_result.success = true;
    out_result.error_message.clear();
    return true;
}

// =============================================================================
// file_trans Implementation
// =============================================================================
file_trans::file_trans(const ftp_info_t& ftp_info, file_trans_mode trans_mode, long verbose)
    : ftp_info_(ftp_info), trans_mode_(trans_mode) {
    options_.verbose = verbose;
    ensure_curl_initialized();
}

file_trans::file_trans(const ftp_info_t& ftp_info,
                       file_trans_mode trans_mode,
                       const file_trans_options_t& options)
    : ftp_info_(ftp_info), trans_mode_(trans_mode), options_(options) {
    ensure_curl_initialized();
}

file_trans_result_t file_trans::trans_file_detailed() {
    file_trans_options_t run_opts = options_;
    const int cfg_retries = config::instance()->get_int("FTP_LOOP_LIMIT", -1);
    const int cfg_timeout = config::instance()->get_int("FTP_TIMEOUT_LIMIT", -1);
    if (cfg_retries >= 0) {
        run_opts.max_retries = cfg_retries;
    }
    if (cfg_timeout > 0) {
        run_opts.connect_timeout_sec = cfg_timeout;
        run_opts.ftp_response_timeout_sec = std::max<long>(cfg_timeout, 60L);
        run_opts.low_speed_time_sec = std::max<long>(cfg_timeout, 60L);
    }

    const std::string remote_url = build_ftp_url(ftp_info_);
    const std::string local_file = join_local_path(ftp_info_);

    if (trans_mode_ == file_trans_mode::put) {
        last_result_ = upload_large(remote_url, local_file, run_opts);
    } else {
        last_result_ = download_large(remote_url, local_file, run_opts);
    }

    const char* verb = (trans_mode_ == file_trans_mode::put) ? "uploaded" : "downloaded";
    if (last_result_.success) {
        log_manager::write(
            app_name(),
            format_string("%s has been %s successfully (%lld bytes, attempts=%d, sha256=%s).",
                          local_file.c_str(),
                          verb,
                          static_cast<long long>(last_result_.bytes_transferred),
                          last_result_.attempts_used,
                          last_result_.sha256.empty() ? "skipped" : last_result_.sha256.c_str()));
    } else {
        log_manager::write(
            app_name(),
            format_string("%s %s failed after %d attempt(s): %s",
                          local_file.c_str(),
                          verb,
                          last_result_.attempts_used,
                          last_result_.error_message.c_str()));
    }
    return last_result_;
}

bool file_trans::trans_file() {
    return trans_file_detailed().success;
}

bool file_trans::upload(const std::string& remote_url,
                        const std::string& local_file,
                        long timeout,
                        long tries,
                        long verbose) {
    file_trans_options_t opts;
    if (timeout > 0) {
        opts.connect_timeout_sec = timeout;
        opts.ftp_response_timeout_sec = std::max<long>(timeout, 60L);
        opts.low_speed_time_sec = std::max<long>(timeout, 60L);
    }
    opts.max_retries = (tries > 1) ? static_cast<int>(tries - 1) : 0;
    opts.verbose = verbose;
    return upload_large(remote_url, local_file, opts).success;
}

bool file_trans::download_to_file(const std::string& remote_url,
                                  const std::string& local_file,
                                  long timeout,
                                  long tries,
                                  long verbose) {
    file_trans_options_t opts;
    if (timeout > 0) {
        opts.connect_timeout_sec = timeout;
        opts.ftp_response_timeout_sec = std::max<long>(timeout, 60L);
        opts.low_speed_time_sec = std::max<long>(timeout, 60L);
    }
    opts.max_retries = (tries > 1) ? static_cast<int>(tries - 1) : 0;
    opts.verbose = verbose;
    return download_large(remote_url, local_file, opts).success;
}

#if CORAL_HAS_CURL

void file_trans::ensure_curl_initialized() {
    static std::once_flag init_once;
    std::call_once(init_once, []() {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });
}

bool file_trans::is_curl_available() noexcept {
    return true;
}

file_trans_result_t file_trans::upload_large(const std::string& remote_url,
                                             const std::string& local_file,
                                             const file_trans_options_t& options) {
    ensure_curl_initialized();
    file_trans_result_t result;

    if (remote_url.empty() || local_file.empty()) {
        result.error_message = "remote_url and local_file must not be empty";
        return result;
    }

    std::FILE* fp = std::fopen(local_file.c_str(), "rb");
    if (!fp) {
        result.error_message = "Failed to open local file for upload: " + local_file;
        return result;
    }
    CORAL_DEFER(if (fp) std::fclose(fp));

    const size_t clamped_buf = std::clamp(options.buffer_size, min_io_buffer_bytes, max_io_buffer_bytes);
    std::vector<char> read_buf(clamped_buf, '\0');
    std::setvbuf(fp, read_buf.data(), _IOFBF, read_buf.size());

    if (!file_seek64(fp, 0, SEEK_END)) {
        result.error_message = "64-bit seek failed on local file: " + local_file;
        return result;
    }
    const int64_t total_local_size = file_tell64(fp);
    if (total_local_size < 0 || !file_seek64(fp, 0, SEEK_SET)) {
        result.error_message = "Failed to determine 64-bit file size: " + local_file;
        return result;
    }

    // Pre-flight integrity verification of source file before spending bandwidth on multi-GiB uploads
    const std::string_view expected_sha = trim_sv(options.expected_sha256);
    if (options.compute_checksums || !expected_sha.empty() || options.check_crc32) {
        int64_t hashed_size = 0;
        if (!compute_file_hashes(local_file, hashed_size, result.sha256, result.crc32)) {
            result.error_message = "Failed to stream source file hashes prior to upload: " + local_file;
            return result;
        }
        if (hashed_size != total_local_size) {
            result.error_message = "Local file size changed while computing pre-upload hash: " + local_file;
            return result;
        }
        if (!expected_sha.empty() && !equals_ci(result.sha256, expected_sha)) {
            result.error_message =
                "Local source file SHA-256 mismatch before upload (expected " +
                std::string(expected_sha) + ", got " + result.sha256 + ")";
            return result;
        }
        if (options.check_crc32 && result.crc32 != options.expected_crc32) {
            result.error_message = "Local source file CRC-32 mismatch before upload";
            return result;
        }
    }

    const std::string scheme = extract_url_scheme(remote_url);
    const bool is_ftp_family = (scheme == "ftp" || scheme == "ftps" || scheme == "sftp");
    const bool use_remote_part = options.atomic_remote_upload && is_ftp_family;
    const std::string active_url = use_remote_part ? (remote_url + ".part") : remote_url;

    const int max_attempts = std::max(1, options.max_retries + 1);
    CURLcode last_rc = CURLE_GOT_NOTHING;
    bool transfer_done = false;
    bool recorded_initial_resume = false;

    for (int attempt = 0; attempt < max_attempts && !transfer_done; ++attempt) {
        if (attempt > 0) {
            sleep_retry_backoff(attempt, options.retry_backoff_ms);
        }
        result.attempts_used = attempt + 1;

        int64_t resume_offset = 0;
        const bool can_probe_resume = options.enable_resume && is_ftp_family && (attempt > 0 || use_remote_part);
        if (can_probe_resume) {
            int64_t remote_existing = -1;
            if (query_remote_file_size(active_url, options, remote_existing) && remote_existing > 0) {
                if (remote_existing == total_local_size) {
                    if (!recorded_initial_resume) {
                        result.resumed_from_offset = remote_existing;
                        recorded_initial_resume = true;
                    }
                    transfer_done = true;
                    last_rc = CURLE_OK;
                    break;
                }
                if (remote_existing < total_local_size) {
                    resume_offset = remote_existing;
                }
            }
        }

        if (!recorded_initial_resume && resume_offset > 0) {
            result.resumed_from_offset = resume_offset;
            recorded_initial_resume = true;
        }

        if (!file_seek64(fp, resume_offset, SEEK_SET)) {
            result.error_message = "64-bit file_seek64 failed before upload attempt";
            return result;
        }
        std::clearerr(fp);

        CURL* curl = curl_easy_init();
        if (!curl) {
            result.error_message = "curl_easy_init failed";
            return result;
        }
        CORAL_DEFER(curl_easy_cleanup(curl));

        upload_stream_ctx_t uctx;
        uctx.fp = fp;
        uctx.total_file_size = total_local_size;
        uctx.base_offset = resume_offset;

        apply_common_curl_options(curl, options);
        curl_easy_setopt(curl, CURLOPT_URL, active_url.c_str());
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
        curl_easy_setopt(curl, CURLOPT_APPEND, (resume_offset > 0) ? 1L : 0L);
        curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE,
                         static_cast<curl_off_t>(total_local_size - resume_offset));
        curl_easy_setopt(curl, CURLOPT_READFUNCTION, upload_read_cb);
        curl_easy_setopt(curl, CURLOPT_READDATA, &uctx);
        curl_easy_setopt(curl, CURLOPT_SEEKFUNCTION, upload_seek_cb);
        curl_easy_setopt(curl, CURLOPT_SEEKDATA, &uctx);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discard_body_cb);

        if (options.create_missing_dirs && is_ftp_family) {
            curl_easy_setopt(curl, CURLOPT_FTP_CREATE_MISSING_DIRS,
                             static_cast<long>(CURLFTP_CREATE_DIR_RETRY));
        }
        if (scheme == "http" || scheme == "https") {
            curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
        }

        progress_bridge_ctx_t pctx;
        pctx.fn = &options.on_progress;
        pctx.fixed_base_offset = resume_offset;
        pctx.known_total_bytes = total_local_size;
        pctx.upload_mode = true;
#if defined(LIBCURL_VERSION_NUM) && (LIBCURL_VERSION_NUM >= 0x072000)
        if (options.on_progress) {
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xfer_progress_cb);
            curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &pctx);
        }
#endif

        last_rc = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &result.response_code);
        result.curl_code = static_cast<int>(last_rc);

        if (pctx.cancelled) {
            result.error_message = "Upload cancelled by progress callback";
            log_manager::write(app_name(), "file_trans::upload_large: " + result.error_message);
            return result;
        }
        if (uctx.unexpected_eof) {
            result.error_message = "Local source file was truncated/modified during upload: " + local_file;
            log_manager::write(app_name(), "file_trans::upload_large: " + result.error_message);
            return result;
        }
        if (uctx.read_io_error) {
            result.error_message = "Disk read I/O error on local source file: " + local_file;
            log_manager::write(app_name(), "file_trans::upload_large: " + result.error_message);
            return result;
        }

        if (last_rc == CURLE_OK) {
            transfer_done = true;
        }
    }

    if (!transfer_done) {
        result.error_message = std::string("Upload failed: ") + curl_easy_strerror(last_rc);
        log_manager::write(app_name(), "file_trans::upload_large: " + result.error_message);
        return result;
    }

    // Post-upload 64-bit remote size verification on FTP/FTPS/SFTP servers supporting SIZE/stat
    if (options.verify_size && is_ftp_family) {
        int64_t remote_final_size = -1;
        if (query_remote_file_size(active_url, options, remote_final_size) &&
            remote_final_size >= 0 && remote_final_size != total_local_size) {
            result.success = false;
            result.error_message =
                "Remote size verification failed after upload (expected " +
                std::to_string(total_local_size) + " bytes, remote has " +
                std::to_string(remote_final_size) + " bytes)";
            log_manager::write(app_name(), "file_trans::upload_large: " + result.error_message);
            return result;
        }
    }

    if (use_remote_part) {
        std::string rename_err;
        if (!rename_remote_staged_file(remote_url, scheme, options, rename_err)) {
            result.success = false;
            result.error_message = rename_err;
            log_manager::write(app_name(), "file_trans::upload_large: " + result.error_message);
            return result;
        }
    }

    result.bytes_transferred = total_local_size;
    result.success = true;
    return result;
}

file_trans_result_t file_trans::download_large(const std::string& remote_url,
                                               const std::string& local_file,
                                               const file_trans_options_t& options) {
    ensure_curl_initialized();
    file_trans_result_t result;

    if (remote_url.empty() || local_file.empty()) {
        result.error_message = "remote_url and local_file must not be empty";
        return result;
    }

    const int max_attempts = std::max(1, options.max_retries + 1);
    CURLcode last_rc = CURLE_GOT_NOTHING;
    int64_t first_resume_offset = -1;
    bool force_fresh_start = false;

    for (int attempt = 0; attempt < max_attempts; ++attempt) {
        if (attempt > 0) {
            sleep_retry_backoff(attempt, options.retry_backoff_ms);
        }
        result.attempts_used = attempt + 1;

        staged_file_writer writer;
        const bool allow_resume = options.enable_resume && !force_fresh_start;
        force_fresh_start = false;

        if (!writer.open(local_file,
                         options.atomic_download,
                         allow_resume,
                         options.buffer_size,
                         options.create_missing_dirs)) {
            result.error_message = "Failed to open local staging file for download: " + local_file;
            log_manager::write(app_name(), "file_trans::download_large: " + result.error_message);
            return result;
        }

        const int64_t resume_offset = writer.attempt_offset();
        if (first_resume_offset < 0) {
            first_resume_offset = resume_offset;
        }

        CURL* curl = curl_easy_init();
        if (!curl) {
            result.error_message = "curl_easy_init failed";
            return result;
        }
        CORAL_DEFER(curl_easy_cleanup(curl));

        transfer_header_meta_t hdr_meta;
        download_stream_ctx_t dctx{&writer, &hdr_meta, false};

        apply_common_curl_options(curl, options);
        curl_easy_setopt(curl, CURLOPT_URL, remote_url.c_str());
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
        curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_capture_cb);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &hdr_meta);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, download_write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &dctx);

        if (resume_offset > 0) {
            curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(resume_offset));
        }

        int64_t live_base_offset = resume_offset;
        progress_bridge_ctx_t pctx;
        pctx.fn = &options.on_progress;
        pctx.base_offset_ptr = &live_base_offset;
        pctx.upload_mode = false;
#if defined(LIBCURL_VERSION_NUM) && (LIBCURL_VERSION_NUM >= 0x072000)
        if (options.on_progress) {
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xfer_progress_cb);
            curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &pctx);
        }
#endif

        last_rc = curl_easy_perform(curl);
        live_base_offset = writer.attempt_offset();
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &result.response_code);
        result.curl_code = static_cast<int>(last_rc);

        if (pctx.cancelled) {
            result.error_message = "Download cancelled by progress callback";
            log_manager::write(app_name(), "file_trans::download_large: " + result.error_message);
            return result;
        }

        // Handle HTTP 416 Range Not Satisfiable when `.part` already equals complete remote size
        if (last_rc != CURLE_OK && resume_offset > 0 &&
            (result.response_code == 416 || last_rc == CURLE_RANGE_ERROR)) {
            if (hdr_meta.content_range_total >= 0 && hdr_meta.content_range_total == resume_offset) {
                if (writer.finalize(hdr_meta.content_range_total, options, result)) {
                    result.resumed_from_offset = first_resume_offset;
                    result.curl_code = 0;
                    return result;
                }
                log_manager::write(app_name(), "file_trans::download_large: " + result.error_message);
                return result;
            }
            // Stale `.part` larger than remote file or server rejected range: restart cleanly from offset 0
            writer.abort_and_remove_staging();
            force_fresh_start = true;
            continue;
        }

        if (writer.has_write_error()) {
            result.error_message = "Local disk write error (possible ENOSPC / disk full): " + writer.working_path();
            log_manager::write(app_name(), "file_trans::download_large: " + result.error_message);
            return result;
        }

        if (last_rc == CURLE_OK) {
            int64_t expected_total = hdr_meta.resolve_expected_total_size(writer.attempt_offset());
#if defined(LIBCURL_VERSION_NUM) && (LIBCURL_VERSION_NUM >= 0x073700)
            if (expected_total < 0) {
                curl_off_t dl_len = -1;
                if (curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &dl_len) == CURLE_OK && dl_len >= 0) {
                    expected_total = writer.attempt_offset() + static_cast<int64_t>(dl_len);
                }
            }
#endif
            if (writer.finalize(expected_total, options, result)) {
                if (first_resume_offset > 0 && writer.attempt_offset() > 0) {
                    result.resumed_from_offset = first_resume_offset;
                }
                return result;
            }
            log_manager::write(app_name(), "file_trans::download_large: " + result.error_message);
            return result;
        }
    }

    result.resumed_from_offset = std::max<int64_t>(0, first_resume_offset);
    result.error_message = std::string("Download failed: ") + curl_easy_strerror(last_rc);
    log_manager::write(app_name(), "file_trans::download_large: " + result.error_message);
    return result;
}

bool file_trans::download(const std::string& remote_url,
                          ftp_file_info_t& ftp_file_info,
                          long verbose) {
    ensure_curl_initialized();

    // If caller supplied a target path without a pre-opened FILE*, use full atomic staged download_large!
    if (ftp_file_info.file == nullptr && ftp_file_info.file_name != nullptr) {
        file_trans_options_t opts;
        opts.verbose = verbose;
        return download_large(remote_url, ftp_file_info.file_name, opts).success;
    }

    if (ftp_file_info.file == nullptr) {
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        std::fclose(ftp_file_info.file);
        ftp_file_info.file = nullptr;
        return false;
    }
    CORAL_DEFER(curl_easy_cleanup(curl));

    file_trans_options_t opts;
    opts.verbose = verbose;
    apply_common_curl_options(curl, opts);
    curl_easy_setopt(curl, CURLOPT_URL, remote_url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,
                     +[](char* ptr, size_t size, size_t nmemb, void* stream) -> size_t {
                         auto* info = static_cast<ftp_file_info_t*>(stream);
                         if (!info || !info->file) {
                             return 0;
                         }
                         const size_t total = size * nmemb;
                         return std::fwrite(ptr, 1, total, info->file);
                     });
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ftp_file_info);

    const CURLcode rc = curl_easy_perform(curl);
    const bool synced = file_sync(ftp_file_info.file);
    const int close_rc = std::fclose(ftp_file_info.file);
    ftp_file_info.file = nullptr;

    if (rc != CURLE_OK || !synced || close_rc != 0) {
        log_manager::write(
            app_name(),
            std::string("file_trans::download error: ") +
                ((rc != CURLE_OK) ? curl_easy_strerror(rc) : "disk flush/sync error"));
        return false;
    }
    return true;
}

http_response_t file_trans::http_get(const std::string& url, long timeout_sec) {
    ensure_curl_initialized();
    CURL* curl = curl_easy_init();
    if (!curl) {
        throw network_error("curl_easy_init failed");
    }
    CORAL_DEFER(curl_easy_cleanup(curl));

    http_response_t resp;
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout_sec);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_string_body_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        throw network_error(std::string("HTTP GET failed: ") + curl_easy_strerror(rc));
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.status_code);
    return resp;
}

http_response_t file_trans::http_post(const std::string& url,
                                      const std::string& body,
                                      const std::string& content_type,
                                      long timeout_sec) {
    ensure_curl_initialized();
    CURL* curl = curl_easy_init();
    if (!curl) {
        throw network_error("curl_easy_init failed");
    }
    CORAL_DEFER(curl_easy_cleanup(curl));

    struct curl_slist* headers = nullptr;
    const std::string ct_header = "Content-Type: " + content_type;
    headers = curl_slist_append(headers, ct_header.c_str());
    CORAL_DEFER(if (headers) curl_slist_free_all(headers));

    http_response_t resp;
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout_sec);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_string_body_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        throw network_error(std::string("HTTP POST failed: ") + curl_easy_strerror(rc));
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.status_code);
    return resp;
}

#else // !CORAL_HAS_CURL

void file_trans::ensure_curl_initialized() {}

bool file_trans::is_curl_available() noexcept {
    return false;
}

file_trans_result_t file_trans::upload_large(const std::string& remote_url,
                                             const std::string& local_file,
                                             const file_trans_options_t& options) {
    (void)remote_url;
    (void)local_file;
    (void)options;
    file_trans_result_t res;
    res.curl_code = -1;
    res.error_message = "Coral was compiled without libcurl support (CORAL_HAS_CURL=0)";
    return res;
}

file_trans_result_t file_trans::download_large(const std::string& remote_url,
                                               const std::string& local_file,
                                               const file_trans_options_t& options) {
    (void)remote_url;
    (void)local_file;
    (void)options;
    file_trans_result_t res;
    res.curl_code = -1;
    res.error_message = "Coral was compiled without libcurl support (CORAL_HAS_CURL=0)";
    return res;
}

bool file_trans::download(const std::string& remote_url,
                          ftp_file_info_t& ftp_file_info,
                          long verbose) {
    (void)remote_url;
    (void)verbose;
    if (ftp_file_info.file) {
        std::fclose(ftp_file_info.file);
        ftp_file_info.file = nullptr;
    }
    return false;
}

http_response_t file_trans::http_get(const std::string& url, long timeout_sec) {
    (void)url;
    (void)timeout_sec;
    throw network_error("Coral was compiled without libcurl support (CORAL_HAS_CURL=0)");
}

http_response_t file_trans::http_post(const std::string& url,
                                      const std::string& body,
                                      const std::string& content_type,
                                      long timeout_sec) {
    (void)url;
    (void)body;
    (void)content_type;
    (void)timeout_sec;
    throw network_error("Coral was compiled without libcurl support (CORAL_HAS_CURL=0)");
}

#endif // CORAL_HAS_CURL

} // namespace coral
