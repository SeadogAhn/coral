/*!
    \file       thread.h
    \brief      Cross-platform cooperative stop-aware thread base class
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_THREAD_H__
#define __CORAL_THREAD_H__

#include "platform.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace coral {

//! Cooperative, stop-aware base thread class (pure snake_case)
class thread {
public:
    thread() = default;

    virtual ~thread() {
        stop();
    }

    thread(const thread&) = delete;
    thread& operator=(const thread&) = delete;

    uint64_t thread_id() const noexcept {
        return tid_.load(std::memory_order_acquire);
    }

    bool is_running() const noexcept {
        return running_.load(std::memory_order_acquire);
    }

    bool stop_requested() const noexcept {
        return stop_requested_.load(std::memory_order_acquire);
    }

    void request_stop() noexcept {
        stop_requested_.store(true, std::memory_order_release);
        cv_.notify_all();
    }

    //! Start the worker thread executing overridden run()
    bool start() {
        std::lock_guard<std::mutex> guard(lifecycle_mtx_);
        if (running_.load(std::memory_order_acquire)) {
            return false;
        }
        if (worker_.joinable()) {
            worker_.join();
        }
        stop_requested_.store(false, std::memory_order_release);
        finished_ = false;
        running_.store(true, std::memory_order_release);

        worker_ = ::std::thread([this]() {
            tid_.store(static_cast<uint64_t>(
                           std::hash<::std::thread::id>{}(::std::this_thread::get_id())),
                       std::memory_order_release);
            try {
                this->run();
            } catch (...) {
            }
            {
                std::lock_guard<std::mutex> lk(cv_mtx_);
                finished_ = true;
                running_.store(false, std::memory_order_release);
            }
            cv_.notify_all();
        });
        return true;
    }

    //! Request cooperative stop, wake up interruptible sleep, and join cleanly
    bool stop() {
        request_stop();
        std::lock_guard<std::mutex> guard(lifecycle_mtx_);
        if (worker_.joinable()) {
            if (worker_.get_id() != ::std::this_thread::get_id()) {
                worker_.join();
            } else {
                worker_.detach();
            }
        }
        tid_.store(0, std::memory_order_release);
        return true;
    }

    //! Wait for thread completion. If `seconds > 0`, returns false on timeout.
    bool wait(unsigned int seconds = 0) {
        if (seconds > 0) {
            std::unique_lock<std::mutex> lk(cv_mtx_);
            const bool done = cv_.wait_for(lk, std::chrono::seconds(seconds),
                                           [this]() { return finished_ || !running_.load(); });
            if (!done) {
                return false;
            }
        }
        std::lock_guard<std::mutex> guard(lifecycle_mtx_);
        if (worker_.joinable() && worker_.get_id() != ::std::this_thread::get_id()) {
            worker_.join();
        }
        return true;
    }

    //! Interruptible sleep: returns early as soon as request_stop() / stop() is called
    void sleep(unsigned int msec) {
        std::unique_lock<std::mutex> lk(cv_mtx_);
        cv_.wait_for(lk, std::chrono::milliseconds(msec),
                     [this]() { return stop_requested_.load(std::memory_order_acquire); });
    }

protected:
    //! Override in derived classes; poll stop_requested() in loops for clean exit
    virtual void run() {}

private:
    std::mutex lifecycle_mtx_;
    std::mutex cv_mtx_;
    std::condition_variable cv_;
    ::std::thread worker_;
    std::atomic<uint64_t> tid_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    bool finished_ = true;
};

} // namespace coral

#endif // __CORAL_THREAD_H__
