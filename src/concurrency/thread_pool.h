/*!
    \file       thread_pool.h
    \brief      Priority-aware modern C++17/20 thread pool with wait_idle and parallel_for
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_THREAD_POOL_H__
#define __CORAL_THREAD_POOL_H__

#include "exception.h"
#include "platform.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace coral {

class thread_pool {
public:
    explicit thread_pool(size_t thread_size = ::std::thread::hardware_concurrency())
        : thread_size_(thread_size > 0 ? thread_size : 4) {
        worker_threads_.reserve(thread_size_);
        for (size_t i = 0; i < thread_size_; ++i) {
            worker_threads_.emplace_back([this]() { this->worker_thread(); });
        }
    }

    virtual ~thread_pool() {
        shutdown(true);
    }

    thread_pool(const thread_pool&) = delete;
    thread_pool& operator=(const thread_pool&) = delete;

    //! Enqueue normal-priority (0) task returning std::future<return_type>
    template <class fn_t, class... args_t>
    auto enqueue_job(fn_t&& f, args_t&&... args)
        -> std::future<std::invoke_result_t<std::decay_t<fn_t>, std::decay_t<args_t>...>> {
        return enqueue_priority(0, std::forward<fn_t>(f), std::forward<args_t>(args)...);
    }

    //! Enqueue prioritized task (higher priority integer executes earlier; FIFO for ties)
    template <class fn_t, class... args_t>
    auto enqueue_priority(int priority, fn_t&& f, args_t&&... args)
        -> std::future<std::invoke_result_t<std::decay_t<fn_t>, std::decay_t<args_t>...>> {
        using return_type = std::invoke_result_t<std::decay_t<fn_t>, std::decay_t<args_t>...>;

        auto bound = std::bind(std::forward<fn_t>(f), std::forward<args_t>(args)...);
        auto task_ptr = std::make_shared<std::packaged_task<return_type()>>(std::move(bound));
        std::future<return_type> res_future = task_ptr->get_future();

        {
            std::lock_guard<std::mutex> lock(mutex_job_queue_);
            if (stop_all_) {
                throw thread_error("Cannot enqueue job on a stopped thread_pool.");
            }
            queue_jobs_.push(scheduled_job{
                priority,
                next_seq_++,
                [task_ptr]() { (*task_ptr)(); }
            });
        }
        job_cv_.notify_one();
        return res_future;
    }

    //! Block until all queued and currently running tasks finish (pool remains usable)
    void wait_idle() {
        std::unique_lock<std::mutex> lock(mutex_job_queue_);
        idle_cv_.wait(lock, [this]() {
            return queue_jobs_.empty() && active_workers_ == 0;
        });
    }

    //! Data-parallel loop over [begin_idx, end_idx) propagating any worker exception
    template <typename index_t, typename body_t>
    void parallel_for(index_t begin_idx, index_t end_idx, body_t&& body, size_t chunk_size = 0) {
        if (end_idx <= begin_idx) {
            return;
        }
        const size_t total = static_cast<size_t>(end_idx - begin_idx);
        if (chunk_size == 0) {
            chunk_size = std::max<size_t>(1, (total + thread_size_ * 4 - 1) / (thread_size_ * 4));
        }

        std::vector<std::future<void>> futures;
        futures.reserve((total + chunk_size - 1) / chunk_size);

        for (size_t offset = 0; offset < total; offset += chunk_size) {
            const index_t chunk_begin = static_cast<index_t>(begin_idx + static_cast<index_t>(offset));
            const index_t chunk_end = static_cast<index_t>(
                begin_idx + static_cast<index_t>(std::min(total, offset + chunk_size)));
            futures.push_back(enqueue_job([chunk_begin, chunk_end, &body]() {
                for (index_t i = chunk_begin; i < chunk_end; ++i) {
                    body(i);
                }
            }));
        }

        for (auto& fut : futures) {
            fut.get();
        }
    }

    //! Data-parallel map over a random-access / sequence container
    template <typename container_t, typename map_fn_t>
    auto parallel_map(const container_t& input, map_fn_t&& fn)
        -> std::vector<std::invoke_result_t<map_fn_t, const typename container_t::value_type&>> {
        using out_t = std::invoke_result_t<map_fn_t, const typename container_t::value_type&>;
        std::vector<out_t> results(input.size());
        if (input.empty()) {
            return results;
        }
        std::vector<const typename container_t::value_type*> ptrs;
        ptrs.reserve(input.size());
        for (const auto& elem : input) {
            ptrs.push_back(&elem);
        }
        parallel_for(size_t{0}, ptrs.size(), [&](size_t idx) {
            results[idx] = fn(*ptrs[idx]);
        });
        return results;
    }

    //! Gracefully (or immediately when drain_queue == false) stop all worker threads
    void shutdown(bool drain_queue = true) noexcept {
        {
            std::lock_guard<std::mutex> lock(mutex_job_queue_);
            if (stop_all_) {
                return;
            }
            stop_all_ = true;
            if (!drain_queue) {
                while (!queue_jobs_.empty()) {
                    queue_jobs_.pop();
                }
            }
        }
        job_cv_.notify_all();
        for (auto& t : worker_threads_) {
            if (t.joinable()) {
                if (t.get_id() != ::std::this_thread::get_id()) {
                    t.join();
                } else {
                    t.detach();
                }
            }
        }
    }

    size_t thread_count() const noexcept { return thread_size_; }

    size_t pending_tasks() const {
        std::lock_guard<std::mutex> lock(mutex_job_queue_);
        return queue_jobs_.size();
    }

    size_t active_workers() const {
        std::lock_guard<std::mutex> lock(mutex_job_queue_);
        return active_workers_;
    }

private:
    struct scheduled_job {
        int priority = 0;
        uint64_t seq = 0;
        std::function<void()> fn;

        bool operator<(const scheduled_job& rhs) const noexcept {
            if (priority != rhs.priority) {
                return priority < rhs.priority;
            }
            return seq > rhs.seq;
        }
    };

    void worker_thread() {
        while (true) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mutex_job_queue_);
                job_cv_.wait(lock, [this]() { return !queue_jobs_.empty() || stop_all_; });
                if (stop_all_ && queue_jobs_.empty()) {
                    return;
                }
                job = std::move(const_cast<scheduled_job&>(queue_jobs_.top()).fn);
                queue_jobs_.pop();
                ++active_workers_;
            }

            try {
                job();
            } catch (...) {
            }

            {
                std::lock_guard<std::mutex> lock(mutex_job_queue_);
                --active_workers_;
                if (queue_jobs_.empty() && active_workers_ == 0) {
                    idle_cv_.notify_all();
                }
            }
        }
    }

    size_t thread_size_;
    std::vector<::std::thread> worker_threads_;
    std::priority_queue<scheduled_job> queue_jobs_;
    mutable std::mutex mutex_job_queue_;
    std::condition_variable job_cv_;
    std::condition_variable idle_cv_;
    uint64_t next_seq_ = 0;
    size_t active_workers_ = 0;
    bool stop_all_ = false;
};

} // namespace coral

#endif // __CORAL_THREAD_POOL_H__
