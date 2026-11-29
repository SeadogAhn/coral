/*!
    \file       encoding.h
    \brief      URL, Hex, Base64 codecs and CRC32, FNV-1a, SHA-256 hash functions
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_UTILITY_ENCODING_H
#define CORAL_UTILITY_ENCODING_H

#include "platform.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace coral {

// URL RFC 3986 Percent-Encoding
CORAL_API std::string url_encode(std::string_view input);
CORAL_API std::string url_decode(std::string_view input);

// Hexadecimal Encoding
CORAL_API std::string hex_encode(const void* data, size_t len, bool uppercase = false);
CORAL_API std::string hex_encode(std::string_view input, bool uppercase = false);
CORAL_API std::vector<uint8_t> hex_decode(std::string_view hex_str);

// Base64 Encoding (Standard & URL-Safe RFC 4648)
CORAL_API std::string base64_encode(const void* data, size_t len, bool url_safe = false);
CORAL_API std::string base64_encode(std::string_view input, bool url_safe = false);
CORAL_API std::vector<uint8_t> base64_decode(std::string_view b64_str);
CORAL_API std::string base64_decode_string(std::string_view b64_str);

// Fast Non-Cryptographic Checksums & Hashes
CORAL_API uint32_t crc32(const void* data, size_t len) noexcept;
CORAL_API uint32_t crc32(std::string_view input) noexcept;

CORAL_API uint64_t fnv1a_64(const void* data, size_t len) noexcept;
CORAL_API uint64_t fnv1a_64(std::string_view input) noexcept;

// Standalone FIPS 180-4 SHA-256
CORAL_API std::array<uint8_t, 32> sha256_bytes(const void* data, size_t len) noexcept;
CORAL_API std::array<uint8_t, 32> sha256_bytes(std::string_view input) noexcept;
CORAL_API std::string sha256_hex(const void* data, size_t len);
CORAL_API std::string sha256_hex(std::string_view input);

//! Incremental constant-memory IEEE 802.3 CRC-32 calculator for large streams/files
class CORAL_API crc32_hasher {
public:
    crc32_hasher() noexcept { reset(); }
    void reset() noexcept { state_ = 0xFFFFFFFFu; }
    void update(const void* data, size_t len) noexcept;
    void update(std::string_view sv) noexcept { update(sv.data(), sv.size()); }
    uint32_t finalize() const noexcept { return state_ ^ 0xFFFFFFFFu; }

private:
    uint32_t state_ = 0xFFFFFFFFu;
};

//! Incremental constant-memory FIPS 180-4 SHA-256 calculator for large streams/files
class CORAL_API sha256_hasher {
public:
    sha256_hasher() noexcept;
    void reset() noexcept;
    void update(const void* data, size_t len) noexcept;
    void update(std::string_view sv) noexcept { update(sv.data(), sv.size()); }
    std::array<uint8_t, 32> finalize_bytes() noexcept;
    std::string finalize_hex();

private:
    void transform(const uint8_t block[64]) noexcept;

    uint8_t block_[64]{};
    uint32_t block_len_ = 0;
    uint64_t total_bits_ = 0;
    uint32_t state_[8]{};
    bool finalized_ = false;
    std::array<uint8_t, 32> digest_{};
};

//! Single-pass 256 KiB streamed file size + SHA-256 + CRC-32 computation (O(1) RAM for >100 GiB files)
CORAL_API bool compute_file_hashes(const std::string& file_path,
                                   int64_t& out_size,
                                   std::string& out_sha256_hex,
                                   uint32_t& out_crc32);

} // namespace coral

#endif // CORAL_UTILITY_ENCODING_H
