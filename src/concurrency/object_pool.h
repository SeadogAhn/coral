/*!
    \file       object_pool.h
    \brief      Thread-safe reusable object pool with lifetime-safe RAII shared_ptr deleter
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_CONCURRENCY_OBJECT_POOL_H
#define CORAL_CONCURRENCY_OBJECT_POOL_H

#include "platform.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace coral {

template <typename elem_t>
class object_pool {
public:
    using factory_fn = std::function<std::unique_ptr<elem_t>()>;
    using reset_fn   = std::function<void(elem_t&)>;

    explicit object_pool(
        size_t initial_size = 0,
        size_t max_idle = 64,
        factory_fn factory = []() { return std::make_unique<elem_t>(); },
        reset_fn on_release = {})
        : state_(std::make_shared<pool_state>(max_idle, std::move(factory), std::move(on_release))) {
        state_->idle.reserve(initial_size);
        for (size_t i = 0; i < initial_size; ++i) {
            state_->idle.push_back(state_->factory());
        }
    }

    object_pool(const object_pool&) = delete;
    object_pool& operator=(const object_pool&) = delete;

    //! Lease an object; automatically recycled to the pool when last shared_ptr copy expires
    std::shared_ptr<elem_t> acquire() {
        std::unique_ptr<elem_t> raw;
        {
            std::lock_guard<std::mutex> lock(state_->mtx);
            if (!state_->idle.empty()) {
                raw = std::move(state_->idle.back());
                state_->idle.pop_back();
            }
        }
        if (!raw) {
            raw = state_->factory();
        }

        std::weak_ptr<pool_state> weak_st = state_;
        elem_t* bare_ptr = raw.release();
        return std::shared_ptr<elem_t>(bare_ptr, [weak_st](elem_t* ptr) noexcept {
            if (!ptr) return;
            if (auto st = weak_st.lock()) {
                try {
                    if (st->on_release) {
                        st->on_release(*ptr);
                    }
                    std::lock_guard<std::mutex> lock(st->mtx);
                    if (st->idle.size() < st->max_idle) {
                        st->idle.emplace_back(ptr);
                        return;
                    }
                } catch (...) {
                }
            }
            delete ptr;
        });
    }

    size_t idle_count() const {
        std::lock_guard<std::mutex> lock(state_->mtx);
        return state_->idle.size();
    }

    void clear_idle() {
        std::lock_guard<std::mutex> lock(state_->mtx);
        state_->idle.clear();
    }

private:
    struct pool_state {
        pool_state(size_t max_cap, factory_fn f, reset_fn r)
            : max_idle(max_cap), factory(std::move(f)), on_release(std::move(r)) {}

        std::mutex mtx;
        size_t max_idle;
        factory_fn factory;
        reset_fn on_release;
        std::vector<std::unique_ptr<elem_t>> idle;
    };

    std::shared_ptr<pool_state> state_;
};

} // namespace coral

#endif // CORAL_CONCURRENCY_OBJECT_POOL_H
