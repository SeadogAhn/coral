/*!
    \file       lru_cache.h
    \brief      Thread-safe O(1) LRU Cache template with optional TTL expiration
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_DATA_LRU_CACHE_H
#define CORAL_DATA_LRU_CACHE_H

#include "platform.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <list>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <utility>

namespace coral {

template <typename key_t, typename value_t>
class lru_cache {
public:
    using clock_type = std::chrono::steady_clock;
    using duration_type = std::chrono::milliseconds;

    explicit lru_cache(size_t capacity,
                       duration_type default_ttl = duration_type::zero())
        : capacity_(capacity > 0 ? capacity : 1),
          default_ttl_(default_ttl) {}

    void put(const key_t& key, value_t value) {
        put(key, std::move(value), default_ttl_);
    }

    void put(const key_t& key, value_t value, duration_type ttl) {
        std::lock_guard<std::mutex> lock(mtx_);
        const auto expires_at = (ttl.count() > 0)
                                    ? (clock_type::now() + ttl)
                                    : clock_type::time_point::max();

        auto it = index_.find(key);
        if (it != index_.end()) {
            it->second->value = std::move(value);
            it->second->expires_at = expires_at;
            items_.splice(items_.begin(), items_, it->second);
            return;
        }

        if (items_.size() >= capacity_) {
            const key_t& oldest_key = items_.back().key;
            index_.erase(oldest_key);
            items_.pop_back();
        }

        items_.push_front(entry_t{key, std::move(value), expires_at});
        index_[items_.front().key] = items_.begin();
    }

    std::optional<value_t> get(const key_t& key) {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = index_.find(key);
        if (it == index_.end()) {
            ++misses_;
            return std::nullopt;
        }
        if (is_expired(*it->second)) {
            items_.erase(it->second);
            index_.erase(it);
            ++misses_;
            return std::nullopt;
        }
        items_.splice(items_.begin(), items_, it->second);
        ++hits_;
        return it->second->value;
    }

    bool contains(const key_t& key) {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = index_.find(key);
        if (it == index_.end()) {
            return false;
        }
        if (is_expired(*it->second)) {
            items_.erase(it->second);
            index_.erase(it);
            return false;
        }
        return true;
    }

    bool erase(const key_t& key) {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = index_.find(key);
        if (it == index_.end()) {
            return false;
        }
        items_.erase(it->second);
        index_.erase(it);
        return true;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mtx_);
        items_.clear();
        index_.clear();
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return items_.size();
    }

    size_t capacity() const noexcept { return capacity_; }
    uint64_t hits() const { std::lock_guard<std::mutex> lock(mtx_); return hits_; }
    uint64_t misses() const { std::lock_guard<std::mutex> lock(mtx_); return misses_; }

private:
    struct entry_t {
        key_t key;
        value_t value;
        clock_type::time_point expires_at;
    };

    static bool is_expired(const entry_t& e) noexcept {
        return e.expires_at != clock_type::time_point::max() &&
               clock_type::now() >= e.expires_at;
    }

    mutable std::mutex mtx_;
    size_t capacity_;
    duration_type default_ttl_;
    std::list<entry_t> items_;
    std::unordered_map<key_t, typename std::list<entry_t>::iterator> index_;
    uint64_t hits_ = 0;
    uint64_t misses_ = 0;
};

} // namespace coral

#endif // CORAL_DATA_LRU_CACHE_H
