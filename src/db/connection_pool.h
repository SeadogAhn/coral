/*!
    \file       connection_pool.h
    \brief      Thread-safe generic database / resource connection pool with health validation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_DB_CONNECTION_POOL_H
#define CORAL_DB_CONNECTION_POOL_H

#include "exception.h"
#include "platform.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>

namespace coral {

template <typename conn_t>
class connection_pool {
public:
    using factory_fn   = std::function<std::unique_ptr<conn_t>()>;
    using validator_fn = std::function<bool(conn_t&)>;

    connection_pool(size_t min_size,
                    size_t max_size,
                    factory_fn factory,
                    validator_fn validator = {})
        : state_(std::make_shared<pool_state>(
              min_size,
              max_size >= min_size ? max_size : (min_size > 0 ? min_size : 1),
              std::move(factory),
              std::move(validator))) {
        for (size_t i = 0; i < state_->min_size; ++i) {
            state_->idle.push_back(state_->factory());
            ++state_->total_created;
        }
    }

    ~connection_pool() {
        close();
    }

    connection_pool(const connection_pool&) = delete;
    connection_pool& operator=(const connection_pool&) = delete;

    //! Lease a connection up to `timeout`; throws coral::timeout_error if exhausted
    template <typename rep_t = int64_t, typename period_t = std::milli>
    std::shared_ptr<conn_t> acquire(
        const std::chrono::duration<rep_t, period_t>& timeout = std::chrono::milliseconds(5000)) {
        std::unique_ptr<conn_t> conn;
        {
            std::unique_lock<std::mutex> lock(state_->mtx);
            const auto deadline = std::chrono::steady_clock::now() + timeout;

            while (true) {
                if (state_->closed) {
                    throw database_error("connection_pool is closed");
                }
                while (!state_->idle.empty()) {
                    auto candidate = std::move(state_->idle.front());
                    state_->idle.pop_front();
                    if (!state_->validator || state_->validator(*candidate)) {
                        conn = std::move(candidate);
                        break;
                    }
                    --state_->total_created;
                }
                if (conn) {
                    ++state_->in_use;
                    break;
                }
                if (state_->total_created < state_->max_size) {
                    ++state_->total_created;
                    ++state_->in_use;
                    lock.unlock();
                    try {
                        conn = state_->factory();
                    } catch (...) {
                        std::lock_guard<std::mutex> relock(state_->mtx);
                        --state_->total_created;
                        --state_->in_use;
                        state_->cv.notify_one();
                        throw;
                    }
                    break;
                }
                if (state_->cv.wait_until(lock, deadline) == std::cv_status::timeout) {
                    throw timeout_error("Timed out waiting for an available connection from pool");
                }
            }
        }

        std::weak_ptr<pool_state> weak_st = state_;
        conn_t* raw_ptr = conn.release();
        return std::shared_ptr<conn_t>(raw_ptr, [weak_st](conn_t* ptr) noexcept {
            if (!ptr) return;
            if (auto st = weak_st.lock()) {
                std::unique_lock<std::mutex> lock(st->mtx);
                --st->in_use;
                if (!st->closed && st->idle.size() < st->max_size) {
                    st->idle.emplace_back(ptr);
                    lock.unlock();
                    st->cv.notify_one();
                    return;
                }
                --st->total_created;
                lock.unlock();
                st->cv.notify_one();
            }
            delete ptr;
        });
    }

    void close() noexcept {
        {
            std::lock_guard<std::mutex> lock(state_->mtx);
            state_->closed = true;
            state_->idle.clear();
        }
        state_->cv.notify_all();
    }

    size_t available_count() const {
        std::lock_guard<std::mutex> lock(state_->mtx);
        return state_->idle.size();
    }

    size_t in_use_count() const {
        std::lock_guard<std::mutex> lock(state_->mtx);
        return state_->in_use;
    }

private:
    struct pool_state {
        pool_state(size_t min_s, size_t max_s, factory_fn f, validator_fn v)
            : min_size(min_s), max_size(max_s), factory(std::move(f)), validator(std::move(v)) {}

        std::mutex mtx;
        std::condition_variable cv;
        size_t min_size;
        size_t max_size;
        size_t total_created = 0;
        size_t in_use = 0;
        bool closed = false;
        factory_fn factory;
        validator_fn validator;
        std::deque<std::unique_ptr<conn_t>> idle;
    };

    std::shared_ptr<pool_state> state_;
};

} // namespace coral

#endif // CORAL_DB_CONNECTION_POOL_H
