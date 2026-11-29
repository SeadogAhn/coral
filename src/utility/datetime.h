/*!
    \file       datetime.h
    \brief      Thread-safe date/time formatting, high-res timers, and token-bucket rate limiter
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef CORAL_UTILITY_DATETIME_H
#define CORAL_UTILITY_DATETIME_H

#include "types.h"

#include <chrono>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>

namespace coral {

//! Current local date & time formatted by time_string_format
CORAL_API std::string datetime_now(time_string_format time_fmt = time_string_format::number_date_1);

//! Current local timestamp with millisecond precision: "YYYY-MM-DD HH:MM:SS.mmm"
CORAL_API std::string datetime_now_ms();

//! Current UTC timestamp in ISO-8601 with milliseconds: "YYYY-MM-DDTHH:MM:SS.mmmZ"
CORAL_API std::string datetime_iso8601_utc();

//! Convert time_t to local formatted string (thread-safe)
CORAL_API std::string time_to_string(std::time_t time_val,
                                     time_string_format time_fmt = time_string_format::number_date_3);

//! Parse formatted local date-time string into time_t (portable across Windows & POSIX)
CORAL_API std::time_t string_to_time(const std::string& str,
                                     time_string_format time_fmt = time_string_format::number_date_3);

//! Current Unix epoch timestamps
CORAL_API int64_t epoch_seconds() noexcept;
CORAL_API int64_t epoch_ms() noexcept;
CORAL_API int64_t epoch_us() noexcept;
CORAL_API int64_t epoch_ns() noexcept;

//! Monotonic high-resolution stopwatch
class CORAL_API elapsed_time {
public:
    elapsed_time() noexcept;
    double nsec() const noexcept;
    double usec() const noexcept; ///< Microseconds (fixed 1e6 multiplier)
    double msec() const noexcept;
    double sec() const noexcept;
    void reset() noexcept;

private:
    std::chrono::steady_clock::time_point starting_;
};

//! RAII scope timer that invokes a callback with elapsed milliseconds on destruction
class scoped_timer {
public:
    using callback_t = std::function<void(double elapsed_ms)>;

    explicit scoped_timer(callback_t on_complete)
        : cb_(std::move(on_complete)) {}

    scoped_timer(const scoped_timer&) = delete;
    scoped_timer& operator=(const scoped_timer&) = delete;

    ~scoped_timer() noexcept {
        if (cb_) {
            try {
                cb_(timer_.msec());
            } catch (...) {
            }
        }
    }

    double elapsed_ms() const noexcept { return timer_.msec(); }

private:
    elapsed_time timer_;
    callback_t cb_;
};

//! Thread-safe Token Bucket rate limiter for API / network / log throttling
class CORAL_API rate_limiter {
public:
    rate_limiter(double tokens_per_second, double burst_capacity = 0.0);

    //! Non-blocking check: consumes `tokens` and returns true if available
    bool try_acquire(double tokens = 1.0);

    //! Blocking acquire: sleeps until `tokens` become available
    void acquire(double tokens = 1.0);

    double available_tokens();

private:
    void refill_locked(std::chrono::steady_clock::time_point now) noexcept;

    std::mutex mtx_;
    double rate_;
    double capacity_;
    double tokens_;
    std::chrono::steady_clock::time_point last_refill_;
};

} // namespace coral

#endif // CORAL_UTILITY_DATETIME_H
