/*!
    \file       blocking_queue.h
    \brief      Bounded and unbounded thread-safe MPMC blocking queue
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_CONCURRENCY_BLOCKING_QUEUE_H
#define CORAL_CONCURRENCY_BLOCKING_QUEUE_H

#include "platform.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace coral {

//! Multi-producer multi-consumer blocking queue (max_capacity == 0 means unbounded)
template <typename elem_t>
class blocking_queue {
public:
    explicit blocking_queue(size_t max_capacity = 0) noexcept
        : max_capacity_(max_capacity) {}

    blocking_queue(const blocking_queue&) = delete;
    blocking_queue& operator=(const blocking_queue&) = delete;

    //! Blocking push; returns false if the queue has been closed
    bool push(elem_t item) {
        std::unique_lock<std::mutex> lock(mtx_);
        not_full_cv_.wait(lock, [this]() {
            return closed_ || max_capacity_ == 0 || queue_.size() < max_capacity_;
        });
        if (closed_) {
            return false;
        }
        queue_.push_back(std::move(item));
        not_empty_cv_.notify_one();
        return true;
    }

    template <typename... args_t>
    bool emplace(args_t&&... args) {
        return push(elem_t(std::forward<args_t>(args)...));
    }

    //! Non-blocking push; returns false if full or closed
    bool try_push(elem_t item) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (closed_ || (max_capacity_ > 0 && queue_.size() >= max_capacity_)) {
            return false;
        }
        queue_.push_back(std::move(item));
        not_empty_cv_.notify_one();
        return true;
    }

    template <typename rep_t, typename period_t>
    bool push_for(elem_t item, const std::chrono::duration<rep_t, period_t>& timeout) {
        std::unique_lock<std::mutex> lock(mtx_);
        const bool ready = not_full_cv_.wait_for(lock, timeout, [this]() {
            return closed_ || max_capacity_ == 0 || queue_.size() < max_capacity_;
        });
        if (!ready || closed_) {
            return false;
        }
        queue_.push_back(std::move(item));
        not_empty_cv_.notify_one();
        return true;
    }

    //! Blocking pop; returns false only when queue is closed AND drained
    bool pop(elem_t& out) {
        std::unique_lock<std::mutex> lock(mtx_);
        not_empty_cv_.wait(lock, [this]() { return closed_ || !queue_.empty(); });
        if (queue_.empty()) {
            return false;
        }
        out = std::move(queue_.front());
        queue_.pop_front();
        not_full_cv_.notify_one();
        return true;
    }

    std::optional<elem_t> pop() {
        elem_t item{};
        if (pop(item)) {
            return std::optional<elem_t>(std::move(item));
        }
        return std::nullopt;
    }

    bool try_pop(elem_t& out) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (queue_.empty()) {
            return false;
        }
        out = std::move(queue_.front());
        queue_.pop_front();
        not_full_cv_.notify_one();
        return true;
    }

    template <typename rep_t, typename period_t>
    bool pop_for(elem_t& out, const std::chrono::duration<rep_t, period_t>& timeout) {
        std::unique_lock<std::mutex> lock(mtx_);
        const bool ready = not_empty_cv_.wait_for(lock, timeout, [this]() {
            return closed_ || !queue_.empty();
        });
        if (!ready || queue_.empty()) {
            return false;
        }
        out = std::move(queue_.front());
        queue_.pop_front();
        not_full_cv_.notify_one();
        return true;
    }

    //! Atomically drain all currently queued items
    std::vector<elem_t> drain() {
        std::vector<elem_t> batch;
        std::lock_guard<std::mutex> lock(mtx_);
        batch.reserve(queue_.size());
        while (!queue_.empty()) {
            batch.push_back(std::move(queue_.front()));
            queue_.pop_front();
        }
        not_full_cv_.notify_all();
        return batch;
    }

    //! Close queue and wake up all blocked producers and consumers
    void close() noexcept {
        std::lock_guard<std::mutex> lock(mtx_);
        closed_ = true;
        not_empty_cv_.notify_all();
        not_full_cv_.notify_all();
    }

    bool is_closed() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return closed_;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return queue_.size();
    }

    bool empty() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return queue_.empty();
    }

private:
    mutable std::mutex mtx_;
    std::condition_variable not_empty_cv_;
    std::condition_variable not_full_cv_;
    std::deque<elem_t> queue_;
    size_t max_capacity_ = 0;
    bool closed_ = false;
};

} // namespace coral

#endif // CORAL_CONCURRENCY_BLOCKING_QUEUE_H
