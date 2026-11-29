/*!
    \file       sync_primitives.h
    \brief      Portable C++17 counting_semaphore, binary_semaphore, latch, barrier, and event
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_CONCURRENCY_SYNC_PRIMITIVES_H
#define CORAL_CONCURRENCY_SYNC_PRIMITIVES_H

#include "exception.h"
#include "platform.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>

namespace coral {

//! Portable C++17 counting semaphore
class counting_semaphore {
public:
    explicit counting_semaphore(ptrdiff_t desired_count = 0)
        : count_(desired_count >= 0 ? desired_count : 0) {}

    counting_semaphore(const counting_semaphore&) = delete;
    counting_semaphore& operator=(const counting_semaphore&) = delete;

    void acquire() {
        std::unique_lock<std::mutex> lock(mtx_);
        cv_.wait(lock, [this]() { return count_ > 0; });
        --count_;
    }

    bool try_acquire() {
        std::lock_guard<std::mutex> lock(mtx_);
        if (count_ > 0) {
            --count_;
            return true;
        }
        return false;
    }

    template <typename rep_t, typename period_t>
    bool try_acquire_for(const std::chrono::duration<rep_t, period_t>& timeout) {
        std::unique_lock<std::mutex> lock(mtx_);
        if (!cv_.wait_for(lock, timeout, [this]() { return count_ > 0; })) {
            return false;
        }
        --count_;
        return true;
    }

    void release(ptrdiff_t update = 1) {
        if (update <= 0) return;
        std::lock_guard<std::mutex> lock(mtx_);
        count_ += update;
        if (update == 1) {
            cv_.notify_one();
        } else {
            cv_.notify_all();
        }
    }

private:
    std::mutex mtx_;
    std::condition_variable cv_;
    ptrdiff_t count_;
};

class binary_semaphore : public counting_semaphore {
public:
    explicit binary_semaphore(ptrdiff_t initial = 0)
        : counting_semaphore(initial > 0 ? 1 : 0) {}
};

//! Single-use downward counter synchronization primitive (C++17 backport of std::latch)
class latch {
public:
    explicit latch(ptrdiff_t expected) : count_(expected > 0 ? expected : 0) {}

    latch(const latch&) = delete;
    latch& operator=(const latch&) = delete;

    void count_down(ptrdiff_t n = 1) {
        std::lock_guard<std::mutex> lock(mtx_);
        count_ -= n;
        if (count_ <= 0) {
            count_ = 0;
            cv_.notify_all();
        }
    }

    bool try_wait() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return count_ == 0;
    }

    void wait() const {
        std::unique_lock<std::mutex> lock(mtx_);
        cv_.wait(lock, [this]() { return count_ == 0; });
    }

    void arrive_and_wait(ptrdiff_t n = 1) {
        std::unique_lock<std::mutex> lock(mtx_);
        count_ -= n;
        if (count_ <= 0) {
            count_ = 0;
            cv_.notify_all();
            return;
        }
        cv_.wait(lock, [this]() { return count_ == 0; });
    }

private:
    mutable std::mutex mtx_;
    mutable std::condition_variable cv_;
    ptrdiff_t count_;
};

//! Reusable multi-phase thread barrier with optional phase completion callback
class barrier {
public:
    using completion_fn = std::function<void()>;

    explicit barrier(ptrdiff_t num_threads, completion_fn on_phase_complete = {})
        : threshold_(num_threads > 0 ? num_threads : 1),
          remaining_(threshold_),
          on_complete_(std::move(on_phase_complete)) {}

    barrier(const barrier&) = delete;
    barrier& operator=(const barrier&) = delete;

    void arrive_and_wait() {
        std::unique_lock<std::mutex> lock(mtx_);
        const size_t my_gen = generation_;
        if (--remaining_ == 0) {
            ++generation_;
            remaining_ = threshold_;
            if (on_complete_) {
                on_complete_();
            }
            cv_.notify_all();
        } else {
            cv_.wait(lock, [this, my_gen]() { return generation_ != my_gen; });
        }
    }

private:
    std::mutex mtx_;
    std::condition_variable cv_;
    ptrdiff_t threshold_;
    ptrdiff_t remaining_;
    size_t generation_ = 0;
    completion_fn on_complete_;
};

//! Manual-reset thread synchronization event
class manual_reset_event {
public:
    explicit manual_reset_event(bool initially_signaled = false)
        : signaled_(initially_signaled) {}

    void set() {
        std::lock_guard<std::mutex> lock(mtx_);
        signaled_ = true;
        cv_.notify_all();
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mtx_);
        signaled_ = false;
    }

    void wait() const {
        std::unique_lock<std::mutex> lock(mtx_);
        cv_.wait(lock, [this]() { return signaled_; });
    }

    template <typename rep_t, typename period_t>
    bool wait_for(const std::chrono::duration<rep_t, period_t>& timeout) const {
        std::unique_lock<std::mutex> lock(mtx_);
        return cv_.wait_for(lock, timeout, [this]() { return signaled_; });
    }

    bool is_set() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return signaled_;
    }

private:
    mutable std::mutex mtx_;
    mutable std::condition_variable cv_;
    bool signaled_ = false;
};

} // namespace coral

#endif // CORAL_CONCURRENCY_SYNC_PRIMITIVES_H
