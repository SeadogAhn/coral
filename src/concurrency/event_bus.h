/*!
    \file       event_bus.h
    \brief      Thread-safe typed Publish/Subscribe Event Bus (sync & async dispatch)
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_CONCURRENCY_EVENT_BUS_H
#define CORAL_CONCURRENCY_EVENT_BUS_H

#include "thread_pool.h"

#include <any>
#include <cstdint>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace coral {

class event_bus {
public:
    using subscription_id = uint64_t;

    //! RAII token that automatically unsubscribes on destruction
    class scoped_subscription {
    public:
        scoped_subscription() = default;
        scoped_subscription(event_bus* bus, subscription_id id) noexcept
            : bus_(bus), id_(id) {}

        scoped_subscription(scoped_subscription&& other) noexcept
            : bus_(other.bus_), id_(other.id_) {
            other.bus_ = nullptr;
            other.id_ = 0;
        }

        scoped_subscription& operator=(scoped_subscription&& other) noexcept {
            if (this != &other) {
                reset();
                bus_ = other.bus_;
                id_ = other.id_;
                other.bus_ = nullptr;
                other.id_ = 0;
            }
            return *this;
        }

        scoped_subscription(const scoped_subscription&) = delete;
        scoped_subscription& operator=(const scoped_subscription&) = delete;

        ~scoped_subscription() noexcept { reset(); }

        void reset() noexcept {
            if (bus_ && id_ != 0) {
                bus_->unsubscribe(id_);
                bus_ = nullptr;
                id_ = 0;
            }
        }

    private:
        event_bus* bus_ = nullptr;
        subscription_id id_ = 0;
    };

    event_bus() = default;
    event_bus(const event_bus&) = delete;
    event_bus& operator=(const event_bus&) = delete;

    template <typename event_t>
    subscription_id subscribe(std::function<void(const event_t&)> handler) {
        std::unique_lock<std::shared_mutex> lock(mtx_);
        const subscription_id id = ++next_id_;
        const std::type_index key(typeid(event_t));
        handlers_[key].push_back(listener_t{
            id,
            [h = std::move(handler)](const void* raw_evt) {
                h(*static_cast<const event_t*>(raw_evt));
            }
        });
        id_to_type_.emplace(id, key);
        return id;
    }

    template <typename event_t>
    CORAL_NODISCARD scoped_subscription subscribe_scoped(std::function<void(const event_t&)> handler) {
        return scoped_subscription(this, subscribe<event_t>(std::move(handler)));
    }

    bool unsubscribe(subscription_id id) noexcept {
        std::unique_lock<std::shared_mutex> lock(mtx_);
        auto map_it = id_to_type_.find(id);
        if (map_it == id_to_type_.end()) {
            return false;
        }
        auto& vec = handlers_[map_it->second];
        vec.erase(std::remove_if(vec.begin(), vec.end(),
                                 [id](const listener_t& l) { return l.id == id; }),
                  vec.end());
        id_to_type_.erase(map_it);
        return true;
    }

    //! Synchronously invoke all registered handlers for `event_t`
    template <typename event_t>
    size_t publish(const event_t& event) const {
        std::vector<erased_fn> snapshot;
        {
            std::shared_lock<std::shared_mutex> lock(mtx_);
            auto it = handlers_.find(std::type_index(typeid(event_t)));
            if (it == handlers_.end()) {
                return 0;
            }
            snapshot.reserve(it->second.size());
            for (const auto& l : it->second) {
                snapshot.push_back(l.fn);
            }
        }
        for (const auto& fn : snapshot) {
            fn(&event);
        }
        return snapshot.size();
    }

    //! Dispatch each subscriber callback asynchronously onto `pool`
    template <typename event_t>
    size_t publish_async(thread_pool& pool, event_t event) const {
        std::vector<erased_fn> snapshot;
        {
            std::shared_lock<std::shared_mutex> lock(mtx_);
            auto it = handlers_.find(std::type_index(typeid(event_t)));
            if (it == handlers_.end()) {
                return 0;
            }
            snapshot.reserve(it->second.size());
            for (const auto& l : it->second) {
                snapshot.push_back(l.fn);
            }
        }
        auto shared_evt = std::make_shared<event_t>(std::move(event));
        for (auto& fn : snapshot) {
            pool.enqueue_job([fn = std::move(fn), shared_evt]() {
                fn(shared_evt.get());
            });
        }
        return snapshot.size();
    }

private:
    using erased_fn = std::function<void(const void*)>;
    struct listener_t {
        subscription_id id = 0;
        erased_fn fn;
    };

    mutable std::shared_mutex mtx_;
    std::unordered_map<std::type_index, std::vector<listener_t>> handlers_;
    std::unordered_map<subscription_id, std::type_index> id_to_type_;
    subscription_id next_id_ = 0;
};

} // namespace coral

#endif // CORAL_CONCURRENCY_EVENT_BUS_H
