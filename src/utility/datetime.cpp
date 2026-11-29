/*!
    \file       datetime.cpp
    \brief      Thread-safe date/time, stopwatch, and token-bucket rate limiter implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "datetime.h"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <thread>

namespace coral {

std::string datetime_now(time_string_format time_fmt) {
    const std::time_t raw_time = std::time(nullptr);
    return time_to_string(raw_time, time_fmt);
}

std::string datetime_now_ms() {
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm local_tm{};
    safe_localtime(tt, local_tm);

    char buf[32] = {0};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local_tm);
    char out[40] = {0};
    std::snprintf(out, sizeof(out), "%s.%03d", buf, static_cast<int>(ms.count()));
    return std::string(out);
}

std::string datetime_iso8601_utc() {
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm utc_tm{};
    safe_gmtime(tt, utc_tm);

    char buf[32] = {0};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &utc_tm);
    char out[40] = {0};
    std::snprintf(out, sizeof(out), "%s.%03dZ", buf, static_cast<int>(ms.count()));
    return std::string(out);
}

std::string time_to_string(std::time_t time_val, time_string_format time_fmt) {
    std::tm tm_val{};
    if (!safe_localtime(time_val, tm_val)) {
        return {};
    }
    char time_buffer[64] = {0};
    const auto it = time_format.find(time_fmt);
    const char* fmt = (it != time_format.end()) ? it->second.c_str() : "%Y-%m-%d %H:%M:%S";
    std::strftime(time_buffer, sizeof(time_buffer), fmt, &tm_val);
    return std::string(time_buffer);
}

std::time_t string_to_time(const std::string& str, time_string_format time_fmt) {
    const auto it = time_format.find(time_fmt);
    const std::string& fmt = (it != time_format.end()) ? it->second : std::string("%Y-%m-%d %H:%M:%S");

    std::tm tm_s{};
    tm_s.tm_isdst = -1;

    if (time_fmt == time_string_format::number_date_1 && str.size() >= 14) {
        if (std::sscanf(str.c_str(), "%4d%2d%2d%2d%2d%2d",
                        &tm_s.tm_year, &tm_s.tm_mon, &tm_s.tm_mday,
                        &tm_s.tm_hour, &tm_s.tm_min, &tm_s.tm_sec) == 6) {
            tm_s.tm_year -= 1900;
            tm_s.tm_mon -= 1;
            return std::mktime(&tm_s);
        }
    } else if (time_fmt == time_string_format::number_date_2 && str.size() >= 14) {
        if (std::sscanf(str.c_str(), "%2d%2d%4d%2d%2d%2d",
                        &tm_s.tm_mday, &tm_s.tm_mon, &tm_s.tm_year,
                        &tm_s.tm_hour, &tm_s.tm_min, &tm_s.tm_sec) == 6) {
            tm_s.tm_year -= 1900;
            tm_s.tm_mon -= 1;
            return std::mktime(&tm_s);
        }
    }

    std::istringstream iss(str);
    iss.imbue(std::locale::classic());
    iss >> std::get_time(&tm_s, fmt.c_str());
    if (iss.fail()) {
        throw parse_error("Failed to parse datetime string: " + str);
    }
    return std::mktime(&tm_s);
}

int64_t epoch_seconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

int64_t epoch_ms() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

int64_t epoch_us() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

int64_t epoch_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

elapsed_time::elapsed_time() noexcept {
    reset();
}

double elapsed_time::nsec() const noexcept {
    return sec() * 1e9;
}

double elapsed_time::usec() const noexcept {
    return sec() * 1e6;
}

double elapsed_time::msec() const noexcept {
    return sec() * 1e3;
}

double elapsed_time::sec() const noexcept {
    const auto current = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(current - starting_).count();
}

void elapsed_time::reset() noexcept {
    starting_ = std::chrono::steady_clock::now();
}

rate_limiter::rate_limiter(double tokens_per_second, double burst_capacity)
    : rate_(tokens_per_second > 0.0 ? tokens_per_second : 1.0),
      capacity_(burst_capacity > 0.0 ? burst_capacity : rate_),
      tokens_(capacity_),
      last_refill_(std::chrono::steady_clock::now()) {}

void rate_limiter::refill_locked(std::chrono::steady_clock::time_point now) noexcept {
    const double elapsed = std::chrono::duration<double>(now - last_refill_).count();
    if (elapsed > 0.0) {
        tokens_ = std::min(capacity_, tokens_ + elapsed * rate_);
        last_refill_ = now;
    }
}

bool rate_limiter::try_acquire(double tokens) {
    std::lock_guard<std::mutex> lock(mtx_);
    refill_locked(std::chrono::steady_clock::now());
    if (tokens_ >= tokens) {
        tokens_ -= tokens;
        return true;
    }
    return false;
}

void rate_limiter::acquire(double tokens) {
    while (true) {
        double wait_sec = 0.0;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            refill_locked(std::chrono::steady_clock::now());
            if (tokens_ >= tokens) {
                tokens_ -= tokens;
                return;
            }
            wait_sec = (tokens - tokens_) / rate_;
        }
        if (wait_sec > 0.0) {
            std::this_thread::sleep_for(std::chrono::duration<double>(wait_sec));
        }
    }
}

double rate_limiter::available_tokens() {
    std::lock_guard<std::mutex> lock(mtx_);
    refill_locked(std::chrono::steady_clock::now());
    return tokens_;
}

} // namespace coral
