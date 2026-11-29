/*!
    \file       thread_lock.h
    \brief      Mutex, Read-Write Lock, TTAS Spinlock, RAII Lockers, and Monitor Synchronized<T>
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_THREADLOCK_H__
#define __CORAL_THREADLOCK_H__

#include "platform.h"

#include <atomic>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <utility>

#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    #include <immintrin.h>
    #define CORAL_CPU_PAUSE() _mm_pause()
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__))
    #define CORAL_CPU_PAUSE() __builtin_ia32_pause()
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__aarch64__)
    #define CORAL_CPU_PAUSE() __asm__ __volatile__("yield" ::: "memory")
#else
    #define CORAL_CPU_PAUSE() std::this_thread::yield()
#endif

namespace coral {

//! Recursive mutex wrapper (backward-compatible with original coral::thread_lock)
class CORAL_API thread_lock {
public:
    thread_lock() = default;
    ~thread_lock() = default;
    thread_lock(const thread_lock&) {}
    thread_lock& operator=(const thread_lock&) noexcept { return *this; }

    bool lock() const {
        mtx_.lock();
        return true;
    }

    bool try_lock() const noexcept {
        return mtx_.try_lock();
    }

    bool unlock() const noexcept {
        mtx_.unlock();
        return true;
    }

    std::recursive_mutex& native() const noexcept { return mtx_; }

private:
    mutable std::recursive_mutex mtx_;
};

//! RAII guard for coral::thread_lock
class thread_locker {
public:
    explicit thread_locker(const thread_lock& lock) : lock_(lock) { lock_.lock(); }
    ~thread_locker() noexcept { lock_.unlock(); }

    thread_locker(const thread_locker&) = delete;
    thread_locker& operator=(const thread_locker&) = delete;

private:
    const thread_lock& lock_;
};

//! Non-recursive lightweight mutex wrapper
class fast_lock {
public:
    fast_lock() = default;
    fast_lock(const fast_lock&) = delete;
    fast_lock& operator=(const fast_lock&) = delete;

    void lock() const { mtx_.lock(); }
    bool try_lock() const noexcept { return mtx_.try_lock(); }
    void unlock() const noexcept { mtx_.unlock(); }
    std::mutex& native() const noexcept { return mtx_; }

private:
    mutable std::mutex mtx_;
};

using fast_locker = std::lock_guard<const fast_lock>;

//! Shared Read-Write lock backed by std::shared_mutex
class rw_lock {
public:
    rw_lock() = default;
    rw_lock(const rw_lock&) = delete;
    rw_lock& operator=(const rw_lock&) = delete;

    void lock_read() const { mtx_.lock_shared(); }
    bool try_lock_read() const noexcept { return mtx_.try_lock_shared(); }
    void unlock_read() const noexcept { mtx_.unlock_shared(); }

    void lock_write() const { mtx_.lock(); }
    bool try_lock_write() const noexcept { return mtx_.try_lock(); }
    void unlock_write() const noexcept { mtx_.unlock(); }

    std::shared_mutex& native() const noexcept { return mtx_; }

private:
    mutable std::shared_mutex mtx_;
};

class read_locker {
public:
    explicit read_locker(const rw_lock& lock) : lock_(lock.native()) {}
    read_locker(const read_locker&) = delete;
    read_locker& operator=(const read_locker&) = delete;
private:
    std::shared_lock<std::shared_mutex> lock_;
};

class write_locker {
public:
    explicit write_locker(const rw_lock& lock) : lock_(lock.native()) {}
    write_locker(const write_locker&) = delete;
    write_locker& operator=(const write_locker&) = delete;
private:
    std::unique_lock<std::shared_mutex> lock_;
};

//! Low-latency Test-and-Test-and-Set (TTAS) spinlock with CPU pause/yield backoff
class spin_lock {
public:
    spin_lock() noexcept = default;
    spin_lock(const spin_lock&) = delete;
    spin_lock& operator=(const spin_lock&) = delete;

    void lock() const noexcept {
        for (;;) {
            if (!locked_.exchange(true, std::memory_order_acquire)) {
                return;
            }
            int spins = 0;
            while (locked_.load(std::memory_order_relaxed)) {
                if (++spins < 32) {
                    CORAL_CPU_PAUSE();
                } else {
                    std::this_thread::yield();
                    spins = 0;
                }
            }
        }
    }

    bool try_lock() const noexcept {
        return !locked_.load(std::memory_order_relaxed) &&
               !locked_.exchange(true, std::memory_order_acquire);
    }

    void unlock() const noexcept {
        locked_.store(false, std::memory_order_release);
    }

private:
    mutable std::atomic<bool> locked_{false};
};

class spin_locker {
public:
    explicit spin_locker(const spin_lock& lock) noexcept : lock_(lock) { lock_.lock(); }
    ~spin_locker() noexcept { lock_.unlock(); }
    spin_locker(const spin_locker&) = delete;
    spin_locker& operator=(const spin_locker&) = delete;
private:
    const spin_lock& lock_;
};

//! Monitor template enforcing read/write-locked access to an encapsulated object
template <typename elem_t>
class synchronized {
public:
    template <typename... args_t>
    explicit synchronized(args_t&&... args) : value_(std::forward<args_t>(args)...) {}

    synchronized(const synchronized&) = delete;
    synchronized& operator=(const synchronized&) = delete;

    template <typename fn_t>
    decltype(auto) with_read_lock(fn_t&& fn) const {
        std::shared_lock<std::shared_mutex> lock(mtx_);
        return std::forward<fn_t>(fn)(value_);
    }

    template <typename fn_t>
    decltype(auto) with_write_lock(fn_t&& fn) {
        std::unique_lock<std::shared_mutex> lock(mtx_);
        return std::forward<fn_t>(fn)(value_);
    }

    elem_t copy() const {
        std::shared_lock<std::shared_mutex> lock(mtx_);
        return value_;
    }

    void assign(elem_t new_val) {
        std::unique_lock<std::shared_mutex> lock(mtx_);
        value_ = std::move(new_val);
    }

private:
    mutable std::shared_mutex mtx_;
    elem_t value_;
};

} // namespace coral

#endif // __CORAL_THREADLOCK_H__
