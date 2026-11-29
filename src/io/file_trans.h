/*!
    \file       file_trans.h
    \brief      Large-file safe, resumable, integrity-verified FTP/FTPS/SFTP & HTTP(S) transfer engine
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_FILE_TRANSFER_H__
#define __CORAL_FILE_TRANSFER_H__

#include "encoding.h"
#include "types.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace coral {

struct ftp_file_info_t {
    const char* file_name = nullptr;
    std::FILE* file = nullptr;
};

enum class file_trans_mode {
    put,
    get
};

struct http_response_t {
    long status_code = 0;
    std::string body;
};

//! Progress & cancellation callback: receives (transferred_bytes, total_bytes).
//! Return false to cleanly cancel the active transfer.
using transfer_progress_fn = std::function<bool(int64_t transferred_bytes, int64_t total_bytes)>;

//! Tuning, stall-detection, resume, staging, and integrity options for multi-GiB / 100+ GiB transfers
struct file_trans_options_t {
    long connect_timeout_sec = 30;            //!< Connection establishment timeout in seconds
    long low_speed_time_sec = 60;             //!< Stall window in seconds (replaces premature wall-clock timeout)
    long low_speed_limit_bps = 1024;          //!< Minimum bytes/sec before transfer is considered stalled
    long ftp_response_timeout_sec = 60;       //!< Control-channel command response timeout for FTP/FTPS/SFTP
    long tcp_keepidle_sec = 60;               //!< TCP keep-alive idle probe delay in seconds
    long tcp_keepintvl_sec = 30;              //!< TCP keep-alive probe interval in seconds
    int max_retries = 5;                      //!< Automatic resume retry count on transient failure
    int retry_backoff_ms = 1000;              //!< Initial retry backoff in ms (exponential up to 30s)
    size_t buffer_size = 256 * 1024;          //!< Socket & stdio I/O buffer size (default 256 KiB)
    int64_t max_send_speed_bps = 0;           //!< Upload bandwidth cap in bytes/sec (0 = unlimited)
    int64_t max_recv_speed_bps = 0;           //!< Download bandwidth cap in bytes/sec (0 = unlimited)
    bool enable_resume = true;                //!< Resume interrupted uploads (64-bit seek/APPEND) & downloads (Range/.part)
    bool atomic_download = true;              //!< Write to `<local>.part`, fsync, verify hashes, then atomic rename
    bool atomic_remote_upload = false;        //!< Upload to `<remote>.part` and rename on FTP/FTPS/SFTP completion
    bool verify_size = true;                  //!< Verify 64-bit byte count matches expected file size
    bool compute_checksums = true;            //!< Compute constant-memory streamed SHA-256 & CRC-32
    bool verify_ssl_peer = true;              //!< Enforce TLS peer certificate & hostname verification
    bool create_missing_dirs = true;          //!< Create missing local/remote parent directories automatically
    std::string expected_sha256;              //!< Optional expected 64-hex SHA-256 digest (case-insensitive)
    uint32_t expected_crc32 = 0;              //!< Optional expected IEEE 802.3 CRC-32 checksum
    bool check_crc32 = false;                 //!< Verify `expected_crc32` when true
    long verbose = 0L;                        //!< libcurl verbose logging flag (0L or 1L)
    transfer_progress_fn on_progress;         //!< Optional 64-bit progress & cancellation callback
};

//! End-to-end transfer execution and integrity verification report
struct file_trans_result_t {
    bool success = false;
    int64_t bytes_transferred = 0;            //!< Final verified total file size in bytes (64-bit)
    int64_t resumed_from_offset = 0;          //!< Initial byte offset resumed from (>0 if resumed)
    int attempts_used = 0;                    //!< Number of attempts executed
    std::string sha256;                       //!< Lowercase 64-hex SHA-256 digest
    uint32_t crc32 = 0;                       //!< IEEE 802.3 CRC-32 checksum
    int curl_code = 0;                        //!< Underlying CURLcode (0 = CURLE_OK)
    long response_code = 0;                   //!< Protocol status code (e.g., 200/206 HTTP, 226 FTP)
    std::string error_message;                //!< Diagnostic description when success == false

    explicit operator bool() const noexcept { return success; }
};

//! Parsed 64-bit transfer protocol header metadata (HTTP status, Content-Length, Content-Range)
struct CORAL_API transfer_header_meta_t {
    int http_status = 0;
    int64_t content_length = -1;
    int64_t content_range_start = -1;
    int64_t content_range_total = -1;
    bool accept_byte_ranges = false;

    void reset() noexcept {
        http_status = 0;
        content_length = -1;
        content_range_start = -1;
        content_range_total = -1;
        accept_byte_ranges = false;
    }

    int64_t resolve_expected_total_size(int64_t resume_offset) const noexcept;
};

//! Safe non-null-terminated 64-bit header parser for HTTP/FTP Content-Length & Content-Range
CORAL_API void parse_transfer_header_line(std::string_view raw_line,
                                          transfer_header_meta_t& meta) noexcept;

//! RAII large-file `.part` staging sink with 64-bit resume, Range-fallback reset, fsync & hash verification
class CORAL_API staged_file_writer {
public:
    staged_file_writer() = default;
    ~staged_file_writer() noexcept;

    staged_file_writer(const staged_file_writer&) = delete;
    staged_file_writer& operator=(const staged_file_writer&) = delete;

    //! Open target (or `<target>.part` when atomic_staging == true) for initial write or 64-bit resume
    bool open(const std::string& target_path,
              bool atomic_staging = true,
              bool enable_resume = true,
              size_t io_buffer_size = 256 * 1024,
              bool create_dirs = true);

    //! Inspect parsed response headers before writing first chunk; resets to offset 0 if server ignored Range (HTTP 200)
    bool apply_response_headers(const transfer_header_meta_t& meta);

    //! Truncate and restart staging file from byte offset 0
    bool reset_to_zero();

    //! Stream chunk to disk (and in-flight SHA-256/CRC-32 hashers when unresumed from 0)
    bool write(const void* data, size_t len);

    //! Flush stdio buffers and execute OS-level fsync/_commit, then close file handle
    bool sync_and_close() noexcept;

    //! Close handle and delete `.part` staging file (used when integrity verification fails)
    void abort_and_remove_staging() noexcept;

    //! Sync to disk, verify 64-bit size + SHA-256 + CRC-32, and atomically rename `.part` -> target
    bool finalize(int64_t expected_total_size,
                  const file_trans_options_t& options,
                  file_trans_result_t& out_result);

    bool is_open() const noexcept { return fp_ != nullptr; }
    bool has_write_error() const noexcept { return write_error_; }
    int64_t initial_offset() const noexcept { return initial_offset_; }
    int64_t attempt_offset() const noexcept { return attempt_offset_; }
    int64_t current_size() const noexcept { return bytes_written_; }
    const std::string& target_path() const noexcept { return target_path_; }
    const std::string& working_path() const noexcept { return working_path_; }

private:
    bool open_handle(bool append_existing);

    std::string target_path_;
    std::string working_path_;
    std::FILE* fp_ = nullptr;
    std::vector<char> stdio_buf_;
    int64_t initial_offset_ = 0;
    int64_t attempt_offset_ = 0;
    int64_t bytes_written_ = 0;
    bool atomic_staging_ = true;
    bool headers_applied_ = false;
    bool hashed_from_zero_ = false;
    bool write_error_ = false;
    sha256_hasher sha256_in_flight_;
    crc32_hasher crc32_in_flight_;
};

//! Thread-safe FTP/FTPS/SFTP and HTTP(S) large-file transfer engine built on libcurl
class CORAL_API file_trans {
public:
    explicit file_trans(const ftp_info_t& ftp_info,
                        file_trans_mode trans_mode = file_trans_mode::put,
                        long verbose = 0L);
    file_trans(const ftp_info_t& ftp_info,
               file_trans_mode trans_mode,
               const file_trans_options_t& options);
    ~file_trans() = default;

    void set_options(const file_trans_options_t& options) { options_ = options; }
    const file_trans_options_t& options() const noexcept { return options_; }
    const file_trans_result_t& last_result() const noexcept { return last_result_; }

    bool trans_file();
    file_trans_result_t trans_file_detailed();

    //! Returns true when Coral was compiled with libcurl (`CORAL_HAS_CURL == 1`)
    static bool is_curl_available() noexcept;

    //! Large-file safe upload with 64-bit seek/resume, stall detection, remote `.part` option & size/hash checks
    static file_trans_result_t upload_large(const std::string& remote_url,
                                            const std::string& local_file,
                                            const file_trans_options_t& options = {});

    //! Large-file safe download with `.part` staging, 64-bit resume, fsync, SHA-256/CRC-32 verification & atomic rename
    static file_trans_result_t download_large(const std::string& remote_url,
                                              const std::string& local_file,
                                              const file_trans_options_t& options = {});

    //! Backward-compatible upload wrapper (delegates to `upload_large`)
    static bool upload(const std::string& remote_url,
                       const std::string& local_file,
                       long timeout = 60L,
                       long tries = 3L,
                       long verbose = 0L);

    //! Backward-compatible download wrapper (uses `download_large` when `ftp_file_info.file == nullptr`)
    static bool download(const std::string& remote_url,
                         ftp_file_info_t& ftp_file_info,
                         long verbose = 0L);

    //! Convenience download wrapper directly to local file path
    static bool download_to_file(const std::string& remote_url,
                                 const std::string& local_file,
                                 long timeout = 60L,
                                 long tries = 3L,
                                 long verbose = 0L);

    //! Convenience HTTP(S) helpers
    static http_response_t http_get(const std::string& url, long timeout_sec = 30);
    static http_response_t http_post(const std::string& url,
                                     const std::string& body,
                                     const std::string& content_type = "application/json",
                                     long timeout_sec = 30);

private:
    static void ensure_curl_initialized();

    ftp_info_t ftp_info_;
    file_trans_mode trans_mode_ = file_trans_mode::put;
    file_trans_options_t options_{};
    file_trans_result_t last_result_{};
};

} // namespace coral

#endif // __CORAL_FILE_TRANSFER_H__
