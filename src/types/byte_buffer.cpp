/*!
    \file       byte_buffer.cpp
    \brief      Endian-aware binary serialization buffer implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "byte_buffer.h"

#include <cctype>
#include <iomanip>
#include <sstream>
#include <utility>

namespace coral {

byte_buffer::byte_buffer(size_t initial_capacity, byte_order order)
    : order_(order) {
    buf_.reserve(initial_capacity);
}

byte_buffer::byte_buffer(std::vector<uint8_t> raw_bytes, byte_order order)
    : buf_(std::move(raw_bytes)), read_pos_(0), order_(order) {}

byte_buffer::byte_buffer(const void* data, size_t len, byte_order order)
    : read_pos_(0), order_(order) {
    if (data && len > 0) {
        const auto* p = static_cast<const uint8_t*>(data);
        buf_.assign(p, p + len);
    }
}

void byte_buffer::clear() noexcept {
    buf_.clear();
    read_pos_ = 0;
}

void byte_buffer::skip(size_t bytes) {
    ensure_readable(bytes);
    read_pos_ += bytes;
}

std::vector<uint8_t> byte_buffer::release_bytes() noexcept {
    read_pos_ = 0;
    return std::move(buf_);
}

void byte_buffer::ensure_readable(size_t len) const {
    if (len > remaining()) {
        throw stream_error("byte_buffer read underflow");
    }
}

uint16_t byte_buffer::to_wire16(uint16_t v) const noexcept {
    if (order_ == byte_order::big_endian) {
        return host_to_net16(v);
    }
    return is_little_endian() ? v : bswap16(v);
}

uint32_t byte_buffer::to_wire32(uint32_t v) const noexcept {
    if (order_ == byte_order::big_endian) {
        return host_to_net32(v);
    }
    return is_little_endian() ? v : bswap32(v);
}

uint64_t byte_buffer::to_wire64(uint64_t v) const noexcept {
    if (order_ == byte_order::big_endian) {
        return host_to_net64(v);
    }
    return is_little_endian() ? v : bswap64(v);
}

void byte_buffer::write_bytes(const void* src, size_t len) {
    if (!src || len == 0) {
        return;
    }
    const auto* p = static_cast<const uint8_t*>(src);
    buf_.insert(buf_.end(), p, p + len);
}

void byte_buffer::write_bool(bool v) {
    write_u8(v ? 1u : 0u);
}

void byte_buffer::write_u8(uint8_t v) {
    buf_.push_back(v);
}

void byte_buffer::write_u16(uint16_t v) {
    uint16_t w = to_wire16(v);
    write_bytes(&w, sizeof(w));
}

void byte_buffer::write_u32(uint32_t v) {
    uint32_t w = to_wire32(v);
    write_bytes(&w, sizeof(w));
}

void byte_buffer::write_u64(uint64_t v) {
    uint64_t w = to_wire64(v);
    write_bytes(&w, sizeof(w));
}

void byte_buffer::write_f32(float v) {
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    write_u32(bits);
}

void byte_buffer::write_f64(double v) {
    uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    write_u64(bits);
}

void byte_buffer::write_string(std::string_view str) {
    if (str.size() > 0xFFFFFFFFull) {
        throw domain_error("String exceeds 32-bit length limit");
    }
    write_u32(static_cast<uint32_t>(str.size()));
    write_bytes(str.data(), str.size());
}

void byte_buffer::read_bytes(void* dst, size_t len) {
    ensure_readable(len);
    if (len > 0 && dst) {
        std::memcpy(dst, buf_.data() + read_pos_, len);
    }
    read_pos_ += len;
}

bool byte_buffer::read_bool() {
    return read_u8() != 0;
}

uint8_t byte_buffer::read_u8() {
    ensure_readable(1);
    return buf_[read_pos_++];
}

uint16_t byte_buffer::read_u16() {
    uint16_t w = 0;
    read_bytes(&w, sizeof(w));
    return to_wire16(w);
}

uint32_t byte_buffer::read_u32() {
    uint32_t w = 0;
    read_bytes(&w, sizeof(w));
    return to_wire32(w);
}

uint64_t byte_buffer::read_u64() {
    uint64_t w = 0;
    read_bytes(&w, sizeof(w));
    return to_wire64(w);
}

float byte_buffer::read_f32() {
    uint32_t bits = read_u32();
    float v = 0.0f;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

double byte_buffer::read_f64() {
    uint64_t bits = read_u64();
    double v = 0.0;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

std::string byte_buffer::read_string(size_t max_allowed_len) {
    const uint32_t len = read_u32();
    if (len > max_allowed_len) {
        throw stream_error("byte_buffer string exceeds maximum allowed length");
    }
    ensure_readable(len);
    std::string out(reinterpret_cast<const char*>(buf_.data() + read_pos_), len);
    read_pos_ += len;
    return out;
}

std::string byte_buffer::to_hex_dump(size_t max_bytes) const {
    const size_t total = (max_bytes > 0 && max_bytes < buf_.size()) ? max_bytes : buf_.size();
    std::ostringstream oss;
    for (size_t offset = 0; offset < total; offset += 16) {
        oss << std::setw(8) << std::setfill('0') << std::hex << offset << "  ";
        for (size_t i = 0; i < 16; ++i) {
            if (offset + i < total) {
                oss << std::setw(2) << std::setfill('0') << std::hex
                    << static_cast<unsigned>(buf_[offset + i]) << ' ';
            } else {
                oss << "   ";
            }
            if (i == 7) {
                oss << ' ';
            }
        }
        oss << " |";
        for (size_t i = 0; i < 16 && (offset + i) < total; ++i) {
            const unsigned char ch = buf_[offset + i];
            oss << (std::isprint(ch) ? static_cast<char>(ch) : '.');
        }
        oss << "|\n";
    }
    return oss.str();
}

} // namespace coral
