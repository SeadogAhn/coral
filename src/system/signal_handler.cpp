/*!
    \file       signal_handler.cpp
    \brief      Cross-platform graceful shutdown coordinator implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "signal_handler.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <mutex>
#include <thread>
#include <vector>

#if defined(CORAL_OS_WINDOWS)
    #include <windows.h>
#endif

namespace coral {

namespace {
std::atomic<bool> g_shutdown_flag{false};
std::atomic<bool> g_hooks_invoked{false};
std::mutex g_hooks_mtx;
std::vector<std::function<void()>> g_hooks;

void run_hooks_once() noexcept {
    if (g_hooks_invoked.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    std::vector<std::function<void()>> copy;
    {
        std::lock_guard<std::mutex> lk(g_hooks_mtx);
        copy = g_hooks;
    }
    for (auto& fn : copy) {
        try {
            if (fn) fn();
        } catch (...) {
        }
    }
}

extern "C" void coral_posix_sig_handler(int /*signum*/) {
    g_shutdown_flag.store(true, std::memory_order_release);
}

#if defined(CORAL_OS_WINDOWS)
BOOL WINAPI coral_console_ctrl_handler(DWORD ctrl_type) {
    switch (ctrl_type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        signal_handler::request_shutdown();
        return TRUE;
    default:
        return FALSE;
    }
}
#endif
} // namespace

void signal_handler::install() {
    static std::once_flag once;
    std::call_once(once, []() {
#if defined(CORAL_OS_WINDOWS)
        ::SetConsoleCtrlHandler(coral_console_ctrl_handler, TRUE);
#endif
        std::signal(SIGINT, coral_posix_sig_handler);
        std::signal(SIGTERM, coral_posix_sig_handler);
    });
}

void signal_handler::on_shutdown(std::function<void()> callback) {
    std::lock_guard<std::mutex> lk(g_hooks_mtx);
    g_hooks.push_back(std::move(callback));
}

bool signal_handler::is_shutdown_requested() noexcept {
    return g_shutdown_flag.load(std::memory_order_acquire);
}

void signal_handler::request_shutdown() noexcept {
    g_shutdown_flag.store(true, std::memory_order_release);
    run_hooks_once();
}

void signal_handler::wait_for_shutdown() {
    while (!g_shutdown_flag.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    run_hooks_once();
}

void signal_handler::reset() noexcept {
    g_shutdown_flag.store(false, std::memory_order_release);
    g_hooks_invoked.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> lk(g_hooks_mtx);
    g_hooks.clear();
}

} // namespace coral
