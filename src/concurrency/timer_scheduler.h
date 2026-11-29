/*!
    \file       timer_scheduler.h
    \brief      Single-thread min-heap delayed & periodic task scheduler
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_CONCURRENCY_TIMER_SCHEDULER_H
#define CORAL_CONCURRENCY_TIMER_SCHEDULER_H

#include "platform.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_set>
#include <vector>

namespace coral {

class timer_scheduler {
public:
    using timer_id = uint64_t;
    using clock_type = std::chrono::steady_clock;
    using task_fn = std::function<void()>;

    timer_scheduler() {
        worker_ = ::std::thread([this]() { run_loop(); });
    }

    ~timer_scheduler() {
        stop();
    }

    timer_scheduler(const timer_scheduler&) = delete;
    timer_scheduler& operator=(const timer_scheduler&) = delete;

    //! Schedule a one-shot callback after `delay`
    template <typename rep_t, typename period_t>
    timer_id schedule_once(const std::chrono::duration<rep_t, period_t>& delay, task_fn fn) {
        return add_timer(
            std::chrono::duration_cast<clock_type::duration>(delay),
            clock_type::duration::zero(),
            std::move(fn),
            false);
    }

    //! Schedule a recurring callback every `interval`
    template <typename rep_t, typename period_t>
    timer_id schedule_periodic(const std::chrono::duration<rep_t, period_t>& interval, task_fn fn) {
        auto dur = std::chrono::duration_cast<clock_type::duration>(interval);
        if (dur <= clock_type::duration::zero()) {
            dur = std::chrono::milliseconds(1);
        }
        return add_timer(dur, dur, std::move(fn), true);
    }

    //! Cancel a scheduled one-shot or periodic timer
    void cancel(timer_id id) {
        std::lock_guard<std::mutex> lock(mtx_);
        cancelled_.insert(id);
    }

    void stop() noexcept {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            if (stopped_) return;
            stopped_ = true;
        }
        cv_.notify_all();
        if (worker_.joinable()) {
            if (worker_.get_id() != ::std::this_thread::get_id()) {
                worker_.join();
            } else {
                worker_.detach();
            }
        }
    }

private:
    struct entry_t {
        timer_id id = 0;
        clock_type::time_point deadline;
        clock_type::duration period{};
        task_fn callback;
        bool periodic = false;

        bool operator>(const entry_t& rhs) const noexcept {
            return deadline > rhs.deadline;
        }
    };

    timer_id add_timer(clock_type::duration initial_delay,
                       clock_type::duration period,
                       task_fn fn,
                       bool periodic) {
        timer_id id = 0;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            id = ++next_id_;
            heap_.push(entry_t{
                id,
                clock_type::now() + initial_delay,
                period,
                std::move(fn),
                periodic
            });
        }
        cv_.notify_one();
        return id;
    }

    void run_loop() {
        std::unique_lock<std::mutex> lock(mtx_);
        while (!stopped_) {
            if (heap_.empty()) {
                cv_.wait(lock, [this]() { return stopped_ || !heap_.empty(); });
                continue;
            }

            const auto next_deadline = heap_.top().deadline;
            if (clock_type::now() < next_deadline) {
                cv_.wait_until(lock, next_deadline);
                continue;
            }

            entry_t current = std::move(const_cast<entry_t&>(heap_.top()));
            heap_.pop();

            if (cancelled_.erase(current.id) > 0) {
                continue;
            }

            task_fn fn_copy = current.callback;
            if (current.periodic) {
                current.deadline = clock_type::now() + current.period;
                heap_.push(std::move(current));
            }

            lock.unlock();
            try {
                if (fn_copy) fn_copy();
            } catch (...) {
            }
            lock.lock();
        }
    }

    std::mutex mtx_;
    std::condition_variable cv_;
    std::priority_queue<entry_t, std::vector<entry_t>, std::greater<entry_t>> heap_;
    std::unordered_set<timer_id> cancelled_;
    ::std::thread worker_;
    timer_id next_id_ = 0;
    bool stopped_ = false;
};

} // namespace coral

#endif // CORAL_CONCURRENCY_TIMER_SCHEDULER_H
