/*!
    \file       alarm_controller.h
    \brief      Cross-platform thread-safe timeout watchdog (replaces UB signal-throwing SIGALRM)
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_ALARMCONTROLLER_H__
#define __CORAL_ALARMCONTROLLER_H__

#include "exception.h"
#include "platform.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <type_traits>

namespace coral {

//! Safe cancellable timeout watchdog (thread-safe & cross-platform)
class alarm_controller {
public:
    using callback_t = std::function<void()>;

    alarm_controller() = default;

    explicit alarm_controller(int seconds, callback_t on_timeout = {}) {
        if (seconds > 0) {
            set_duration_ms(seconds * 1000, std::move(on_timeout));
        }
    }

    ~alarm_controller() noexcept {
        cancel();
    }

    alarm_controller(const alarm_controller&) = delete;
    alarm_controller& operator=(const alarm_controller&) = delete;

    void set_duration(int seconds, callback_t on_timeout = {}) {
        if (seconds <= 0) {
            cancel();
        } else {
            set_duration_ms(seconds * 1000, std::move(on_timeout));
        }
    }

    void set_duration_ms(int milliseconds, callback_t on_timeout = {}) {
        cancel();
        if (milliseconds <= 0) {
            return;
        }
        expired_.store(false, std::memory_order_release);
        cancelled_ = false;
        watcher_ = std::thread([this, milliseconds, cb = std::move(on_timeout)]() {
            std::unique_lock<std::mutex> lock(mtx_);
            const bool was_cancelled = cv_.wait_for(
                lock, std::chrono::milliseconds(milliseconds),
                [this]() { return cancelled_; });
            if (!was_cancelled) {
                expired_.store(true, std::memory_order_release);
                lock.unlock();
                if (cb) {
                    try { cb(); } catch (...) {}
                }
            }
        });
    }

    void cancel() noexcept {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            cancelled_ = true;
        }
        cv_.notify_all();
        if (watcher_.joinable()) {
            if (watcher_.get_id() != std::this_thread::get_id()) {
                watcher_.join();
            } else {
                watcher_.detach();
            }
        }
    }

    bool expired() const noexcept {
        return expired_.load(std::memory_order_acquire);
    }

    //! Safe synchronous check: throws coral::timeout_error on the calling thread if expired
    void check_timeout() const {
        if (expired()) {
            throw timeout_error("the time has passed.");
        }
    }

private:
    std::mutex mtx_;
    std::condition_variable cv_;
    std::thread watcher_;
    std::atomic<bool> expired_{false};
    bool cancelled_ = false;
};

//! Execute `fn` asynchronously and throw `coral::timeout_error` if it exceeds `timeout`
template <typename rep_t, typename period_t, typename fn_t>
auto run_with_timeout(const std::chrono::duration<rep_t, period_t>& timeout, fn_t&& fn)
    -> std::invoke_result_t<fn_t> {
    using ret_t = std::invoke_result_t<fn_t>;
    auto promise_ptr = std::make_shared<std::promise<ret_t>>();
    std::future<ret_t> fut = promise_ptr->get_future();

    std::thread([promise_ptr, f = std::forward<fn_t>(fn)]() mutable {
        try {
            if constexpr (std::is_void_v<ret_t>) {
                f();
                promise_ptr->set_value();
            } else {
                promise_ptr->set_value(f());
            }
        } catch (...) {
            promise_ptr->set_exception(std::current_exception());
        }
    }).detach();

    if (fut.wait_for(timeout) == std::future_status::timeout) {
        throw timeout_error("Operation timed out");
    }
    return fut.get();
}

} // namespace coral

#endif // __CORAL_ALARMCONTROLLER_H__
