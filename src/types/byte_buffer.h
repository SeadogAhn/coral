/*!
    \file       byte_buffer.h
    \brief      Endian-aware binary serialization buffer and hex-dump utility
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_TYPES_BYTE_BUFFER_H
#define CORAL_TYPES_BYTE_BUFFER_H

#include "exception.h"
#include "platform.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace coral {

enum class byte_order {
    big_endian,    ///< Network byte order (default)
    little_endian  ///< x86/ARM little-endian order
};

//! Contiguous binary packet / file serialization buffer
class CORAL_API byte_buffer {
public:
    explicit byte_buffer(size_t initial_capacity = 256,
                         byte_order order = byte_order::big_endian);
    explicit byte_buffer(std::vector<uint8_t> raw_bytes,
                         byte_order order = byte_order::big_endian);
    byte_buffer(const void* data, size_t len,
                byte_order order = byte_order::big_endian);

    void clear() noexcept;
    void reserve(size_t cap) { buf_.reserve(cap); }
    void rewind() noexcept { read_pos_ = 0; }
    void skip(size_t bytes);

    size_t size() const noexcept { return buf_.size(); }
    bool empty() const noexcept { return buf_.empty(); }
    size_t read_pos() const noexcept { return read_pos_; }
    size_t remaining() const noexcept { return buf_.size() - read_pos_; }
    bool eof() const noexcept { return read_pos_ >= buf_.size(); }

    const uint8_t* data() const noexcept { return buf_.data(); }
    uint8_t* data() noexcept { return buf_.data(); }
    const std::vector<uint8_t>& bytes() const noexcept { return buf_; }
    std::vector<uint8_t> release_bytes() noexcept;

    byte_order order() const noexcept { return order_; }
    void set_order(byte_order order) noexcept { order_ = order; }

    // Writers
    void write_bytes(const void* src, size_t len);
    void write_bool(bool v);
    void write_u8(uint8_t v);
    void write_i8(int8_t v) { write_u8(static_cast<uint8_t>(v)); }
    void write_u16(uint16_t v);
    void write_i16(int16_t v) { write_u16(static_cast<uint16_t>(v)); }
    void write_u32(uint32_t v);
    void write_i32(int32_t v) { write_u32(static_cast<uint32_t>(v)); }
    void write_u64(uint64_t v);
    void write_i64(int64_t v) { write_u64(static_cast<uint64_t>(v)); }
    void write_f32(float v);
    void write_f64(double v);
    //! Writes 32-bit unsigned length prefix followed by UTF-8/raw string bytes
    void write_string(std::string_view str);

    // Readers (throw coral::stream_error on bounds underflow)
    void read_bytes(void* dst, size_t len);
    bool read_bool();
    uint8_t read_u8();
    int8_t read_i8() { return static_cast<int8_t>(read_u8()); }
    uint16_t read_u16();
    int16_t read_i16() { return static_cast<int16_t>(read_u16()); }
    uint32_t read_u32();
    int32_t read_i32() { return static_cast<int32_t>(read_u32()); }
    uint64_t read_u64();
    int64_t read_i64() { return static_cast<int64_t>(read_u64()); }
    float read_f32();
    double read_f64();
    std::string read_string(size_t max_allowed_len = 64u * 1024u * 1024u);

    //! Human-readable hex + ASCII diagnostic dump
    std::string to_hex_dump(size_t max_bytes = 0) const;

private:
    void ensure_readable(size_t len) const;
    uint16_t to_wire16(uint16_t v) const noexcept;
    uint32_t to_wire32(uint32_t v) const noexcept;
    uint64_t to_wire64(uint64_t v) const noexcept;

    std::vector<uint8_t> buf_;
    size_t read_pos_ = 0;
    byte_order order_ = byte_order::big_endian;
};

} // namespace coral

#endif // CORAL_TYPES_BYTE_BUFFER_H
