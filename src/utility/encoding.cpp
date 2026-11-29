/*!
    \file       encoding.cpp
    \brief      URL, Hex, Base64 codecs and streaming CRC32, FNV-1a, SHA-256 implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "encoding.h"
#include "exception.h"

#include <cctype>
#include <cstdio>
#include <cstring>

namespace coral {

namespace {

inline int hex_nibble(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline bool is_url_unreserved(unsigned char ch) noexcept {
    return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~';
}

const std::array<uint32_t, 256>& crc32_table() noexcept {
    static const std::array<uint32_t, 256> table = []() {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[i] = c;
        }
        return t;
    }();
    return table;
}

constexpr uint32_t rotr32(uint32_t x, uint32_t n) noexcept {
    return (x >> n) | (x << (32 - n));
}

} // namespace

std::string url_encode(std::string_view input) {
    static constexpr char hex_digits[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() + input.size() / 4);
    for (char raw : input) {
        const auto ch = static_cast<unsigned char>(raw);
        if (is_url_unreserved(ch)) {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(hex_digits[(ch >> 4) & 0x0Fu]);
            out.push_back(hex_digits[ch & 0x0Fu]);
        }
    }
    return out;
}

std::string url_decode(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (ch == '%' && i + 2 < input.size()) {
            const int hi = hex_nibble(input[i + 1]);
            const int lo = hex_nibble(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        } else if (ch == '+') {
            out.push_back(' ');
            continue;
        }
        out.push_back(ch);
    }
    return out;
}

std::string hex_encode(const void* data, size_t len, bool uppercase) {
    static constexpr char lower_digits[] = "0123456789abcdef";
    static constexpr char upper_digits[] = "0123456789ABCDEF";
    const char* digits = uppercase ? upper_digits : lower_digits;

    std::string out;
    out.resize(len * 2);
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) {
        out[i * 2]     = digits[(bytes[i] >> 4) & 0x0Fu];
        out[i * 2 + 1] = digits[bytes[i] & 0x0Fu];
    }
    return out;
}

std::string hex_encode(std::string_view input, bool uppercase) {
    return hex_encode(input.data(), input.size(), uppercase);
}

std::vector<uint8_t> hex_decode(std::string_view hex_str) {
    if (hex_str.size() % 2 != 0) {
        throw parse_error("hex_decode requires an even-length hex string");
    }
    std::vector<uint8_t> out(hex_str.size() / 2);
    for (size_t i = 0; i < out.size(); ++i) {
        const int hi = hex_nibble(hex_str[i * 2]);
        const int lo = hex_nibble(hex_str[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            throw parse_error("Invalid hex character in hex_decode");
        }
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return out;
}

std::string base64_encode(const void* data, size_t len, bool url_safe) {
    static constexpr char std_alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static constexpr char url_alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    const char* alpha = url_safe ? url_alphabet : std_alphabet;

    if (!data || len == 0) {
        return {};
    }
    const auto* bytes = static_cast<const uint8_t*>(data);
    std::string out;
    out.reserve(((len + 2) / 3) * 4);

    size_t i = 0;
    while (i + 2 < len) {
        const uint32_t triple = (static_cast<uint32_t>(bytes[i]) << 16) |
                                (static_cast<uint32_t>(bytes[i + 1]) << 8) |
                                static_cast<uint32_t>(bytes[i + 2]);
        out.push_back(alpha[(triple >> 18) & 0x3Fu]);
        out.push_back(alpha[(triple >> 12) & 0x3Fu]);
        out.push_back(alpha[(triple >> 6) & 0x3Fu]);
        out.push_back(alpha[triple & 0x3Fu]);
        i += 3;
    }

    const size_t rem = len - i;
    if (rem == 1) {
        const uint32_t v = static_cast<uint32_t>(bytes[i]) << 16;
        out.push_back(alpha[(v >> 18) & 0x3Fu]);
        out.push_back(alpha[(v >> 12) & 0x3Fu]);
        if (!url_safe) {
            out.push_back('=');
            out.push_back('=');
        }
    } else if (rem == 2) {
        const uint32_t v = (static_cast<uint32_t>(bytes[i]) << 16) |
                           (static_cast<uint32_t>(bytes[i + 1]) << 8);
        out.push_back(alpha[(v >> 18) & 0x3Fu]);
        out.push_back(alpha[(v >> 12) & 0x3Fu]);
        out.push_back(alpha[(v >> 6) & 0x3Fu]);
        if (!url_safe) {
            out.push_back('=');
        }
    }
    return out;
}

std::string base64_encode(std::string_view input, bool url_safe) {
    return base64_encode(input.data(), input.size(), url_safe);
}

std::vector<uint8_t> base64_decode(std::string_view b64_str) {
    auto decode_char = [](unsigned char c) noexcept -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    };

    std::vector<uint8_t> out;
    out.reserve((b64_str.size() * 3) / 4);

    uint32_t val = 0;
    int bits = -8;
    for (char raw : b64_str) {
        const auto c = static_cast<unsigned char>(raw);
        if (std::isspace(c)) continue;
        if (c == '=') break;
        const int d = decode_char(c);
        if (d < 0) {
            throw parse_error("Invalid character in base64_decode");
        }
        val = (val << 6) | static_cast<uint32_t>(d);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<uint8_t>((val >> bits) & 0xFFu));
            bits -= 8;
        }
    }
    return out;
}

std::string base64_decode_string(std::string_view b64_str) {
    const auto decoded = base64_decode(b64_str);
    return std::string(reinterpret_cast<const char*>(decoded.data()), decoded.size());
}

void crc32_hasher::update(const void* data, size_t len) noexcept {
    if (!data || len == 0) {
        return;
    }
    const auto& tbl = crc32_table();
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t crc = state_;
    for (size_t i = 0; i < len; ++i) {
        crc = tbl[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
    }
    state_ = crc;
}

uint32_t crc32(const void* data, size_t len) noexcept {
    crc32_hasher hasher;
    hasher.update(data, len);
    return hasher.finalize();
}

uint32_t crc32(std::string_view input) noexcept {
    return crc32(input.data(), input.size());
}

uint64_t fnv1a_64(const void* data, size_t len) noexcept {
    uint64_t hash = 14695981039346656037ull;
    if (!data || len == 0) {
        return hash;
    }
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) {
        hash ^= static_cast<uint64_t>(bytes[i]);
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t fnv1a_64(std::string_view input) noexcept {
    return fnv1a_64(input.data(), input.size());
}

sha256_hasher::sha256_hasher() noexcept {
    reset();
}

void sha256_hasher::reset() noexcept {
    total_bits_ = 0;
    block_len_ = 0;
    finalized_ = false;
    state_[0] = 0x6a09e667u;
    state_[1] = 0xbb67ae85u;
    state_[2] = 0x3c6ef372u;
    state_[3] = 0xa54ff53au;
    state_[4] = 0x510e527fu;
    state_[5] = 0x9b05688cu;
    state_[6] = 0x1f83d9abu;
    state_[7] = 0x5be0cd19u;
}

void sha256_hasher::transform(const uint8_t block[64]) noexcept {
    static constexpr uint32_t round_constants[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };

    uint32_t m[64];
    for (int i = 0, j = 0; i < 16; ++i, j += 4) {
        m[i] = (static_cast<uint32_t>(block[j]) << 24) |
               (static_cast<uint32_t>(block[j + 1]) << 16) |
               (static_cast<uint32_t>(block[j + 2]) << 8) |
               (static_cast<uint32_t>(block[j + 3]));
    }
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr32(m[i - 15], 7) ^ rotr32(m[i - 15], 18) ^ (m[i - 15] >> 3);
        const uint32_t s1 = rotr32(m[i - 2], 17) ^ rotr32(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }

    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
    uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];

    for (int i = 0; i < 64; ++i) {
        const uint32_t sigma_1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        const uint32_t ch = (e & f) ^ ((~e) & g);
        const uint32_t temp1 = h + sigma_1 + ch + round_constants[i] + m[i];
        const uint32_t sigma_0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = sigma_0 + maj;

        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }

    state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
    state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
}

void sha256_hasher::update(const void* data, size_t len) noexcept {
    if (!data || len == 0 || finalized_) {
        return;
    }
    const auto* bytes = static_cast<const uint8_t*>(data);
    size_t offset = 0;

    if (block_len_ > 0) {
        const size_t space = 64 - block_len_;
        const size_t take = (len < space) ? len : space;
        std::memcpy(block_ + block_len_, bytes, take);
        block_len_ += static_cast<uint32_t>(take);
        offset += take;
        if (block_len_ == 64) {
            transform(block_);
            total_bits_ += 512;
            block_len_ = 0;
        }
    }

    while (offset + 64 <= len) {
        transform(bytes + offset);
        total_bits_ += 512;
        offset += 64;
    }

    if (offset < len) {
        const size_t rem = len - offset;
        std::memcpy(block_, bytes + offset, rem);
        block_len_ = static_cast<uint32_t>(rem);
    }
}

std::array<uint8_t, 32> sha256_hasher::finalize_bytes() noexcept {
    if (finalized_) {
        return digest_;
    }

    uint32_t i = block_len_;
    if (block_len_ < 56) {
        block_[i++] = 0x80;
        while (i < 56) block_[i++] = 0x00;
    } else {
        block_[i++] = 0x80;
        while (i < 64) block_[i++] = 0x00;
        transform(block_);
        std::memset(block_, 0, 56);
    }

    total_bits_ += static_cast<uint64_t>(block_len_) * 8ull;
    block_[63] = static_cast<uint8_t>(total_bits_);
    block_[62] = static_cast<uint8_t>(total_bits_ >> 8);
    block_[61] = static_cast<uint8_t>(total_bits_ >> 16);
    block_[60] = static_cast<uint8_t>(total_bits_ >> 24);
    block_[59] = static_cast<uint8_t>(total_bits_ >> 32);
    block_[58] = static_cast<uint8_t>(total_bits_ >> 40);
    block_[57] = static_cast<uint8_t>(total_bits_ >> 48);
    block_[56] = static_cast<uint8_t>(total_bits_ >> 56);
    transform(block_);

    for (int j = 0; j < 4; ++j) {
        for (int k = 0; k < 8; ++k) {
            digest_[j + k * 4] = static_cast<uint8_t>((state_[k] >> (24 - j * 8)) & 0xFFu);
        }
    }
    finalized_ = true;
    return digest_;
}

std::string sha256_hasher::finalize_hex() {
    const auto d = finalize_bytes();
    return hex_encode(d.data(), d.size(), false);
}

std::array<uint8_t, 32> sha256_bytes(const void* data, size_t len) noexcept {
    sha256_hasher hasher;
    hasher.update(data, len);
    return hasher.finalize_bytes();
}

std::array<uint8_t, 32> sha256_bytes(std::string_view input) noexcept {
    return sha256_bytes(input.data(), input.size());
}

std::string sha256_hex(const void* data, size_t len) {
    sha256_hasher hasher;
    hasher.update(data, len);
    return hasher.finalize_hex();
}

std::string sha256_hex(std::string_view input) {
    return sha256_hex(input.data(), input.size());
}

bool compute_file_hashes(const std::string& file_path,
                         int64_t& out_size,
                         std::string& out_sha256_hex,
                         uint32_t& out_crc32) {
    std::FILE* fp = std::fopen(file_path.c_str(), "rb");
    if (!fp) {
        return false;
    }

    constexpr size_t chunk_bytes = 256u * 1024u;
    std::vector<uint8_t> buffer(chunk_bytes);
    sha256_hasher sha;
    crc32_hasher crc;
    int64_t total_read = 0;

    while (true) {
        const size_t n = std::fread(buffer.data(), 1, buffer.size(), fp);
        if (n > 0) {
            sha.update(buffer.data(), n);
            crc.update(buffer.data(), n);
            total_read += static_cast<int64_t>(n);
        }
        if (n < buffer.size()) {
            if (std::ferror(fp)) {
                std::fclose(fp);
                return false;
            }
            break;
        }
    }

    std::fclose(fp);
    out_size = total_read;
    out_sha256_hex = sha.finalize_hex();
    out_crc32 = crc.finalize();
    return true;
}

} // namespace coral
