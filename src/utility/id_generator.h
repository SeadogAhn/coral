/*!
    \file       id_generator.h
    \brief      Thread-safe RFC 4122 UUID v4 and 64-bit Snowflake ID generators
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_UTILITY_ID_GENERATOR_H
#define CORAL_UTILITY_ID_GENERATOR_H

#include "datetime.h"
#include "platform.h"

#include <array>
#include <cstdio>
#include <cstdint>
#include <mutex>
#include <random>
#include <string>
#include <thread>

namespace coral {

namespace detail {
inline std::mt19937_64& thread_rng() {
    thread_local std::mt19937_64 engine([]() {
        std::random_device rd;
        std::seed_seq seq{rd(), rd(), rd(), rd(),
                          static_cast<unsigned>(coral::current_pid()),
                          static_cast<unsigned>(coral::epoch_ns() & 0xFFFFFFFFull)};
        return std::mt19937_64(seq);
    }());
    return engine;
}
} // namespace detail

//! Generate RFC 4122 version 4 UUID string ("xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx")
inline std::string uuid_v4() {
    auto& rng = detail::thread_rng();
    const uint64_t hi = rng();
    const uint64_t lo = rng();

    std::array<uint8_t, 16> b{};
    for (int i = 0; i < 8; ++i) {
        b[i]     = static_cast<uint8_t>((hi >> (i * 8)) & 0xFFu);
        b[i + 8] = static_cast<uint8_t>((lo >> (i * 8)) & 0xFFu);
    }
    b[6] = static_cast<uint8_t>((b[6] & 0x0Fu) | 0x40u); // version 4
    b[8] = static_cast<uint8_t>((b[8] & 0x3Fu) | 0x80u); // variant 10xx

    char out[37] = {0};
    std::snprintf(out, sizeof(out),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                  b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(out);
}

//! Thread-safe k-sortable 64-bit Snowflake ID generator (41b timestamp | 10b node | 12b seq)
class snowflake_generator {
public:
    static constexpr int64_t custom_epoch_ms = 1704067200000LL; // 2024-01-01T00:00:00Z

    explicit snowflake_generator(uint16_t node_id = 0) noexcept
        : node_id_(static_cast<uint16_t>(node_id & 0x03FFu)) {}

    uint64_t next_id() {
        std::lock_guard<std::mutex> lock(mtx_);
        int64_t ts = current_ms();
        if (ts < last_ts_) {
            ts = last_ts_;
        }
        if (ts == last_ts_) {
            sequence_ = static_cast<uint16_t>((sequence_ + 1) & 0x0FFFu);
            if (sequence_ == 0) {
                while (ts <= last_ts_) {
                    std::this_thread::yield();
                    ts = current_ms();
                }
            }
        } else {
            sequence_ = 0;
        }
        last_ts_ = ts;

        const uint64_t elapsed = static_cast<uint64_t>(ts - custom_epoch_ms);
        return ((elapsed & 0x1FFFFFFFFFFull) << 22) |
               (static_cast<uint64_t>(node_id_) << 12) |
               static_cast<uint64_t>(sequence_);
    }

private:
    static int64_t current_ms() noexcept { return epoch_ms(); }

    std::mutex mtx_;
    uint16_t node_id_ = 0;
    uint16_t sequence_ = 0;
    int64_t last_ts_ = -1;
};

} // namespace coral

#endif // CORAL_UTILITY_ID_GENERATOR_H
