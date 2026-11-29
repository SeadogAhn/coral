/*!
    \file       file_watcher.cpp
    \brief      Stoppable C++17 directory file modification monitor implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "file_watcher.h"

#include <system_error>

namespace coral {

namespace fs = std::filesystem;

file_watcher::file_watcher(const std::string& directory_path,
                           std::chrono::duration<int, std::milli> delay)
    : directory_path_(directory_path), delay_(delay) {
    std::error_code ec;
    if (fs::exists(directory_path_, ec) && fs::is_directory(directory_path_, ec)) {
        for (const auto& entry : fs::recursive_directory_iterator(directory_path_, ec)) {
            std::error_code status_ec;
            if (entry.is_regular_file(status_ec)) {
                auto ftime = entry.last_write_time(status_ec);
                if (!status_ec) {
                    tracked_files_[entry.path().string()] = ftime;
                }
            }
        }
    }
}

file_watcher::~file_watcher() {
    stop();
}

void file_watcher::poll_once(const callback_t& actor) {
    std::error_code ec;
    for (auto it = tracked_files_.begin(); it != tracked_files_.end();) {
        if (!fs::exists(it->first, ec)) {
            if (actor) actor(it->first, file_status::erased);
            it = tracked_files_.erase(it);
        } else {
            ++it;
        }
    }

    if (!fs::exists(directory_path_, ec) || !fs::is_directory(directory_path_, ec)) {
        return;
    }

    for (const auto& entry : fs::recursive_directory_iterator(directory_path_, ec)) {
        std::error_code status_ec;
        if (!entry.is_regular_file(status_ec)) {
            continue;
        }
        const auto current_time = entry.last_write_time(status_ec);
        if (status_ec) {
            continue;
        }
        const std::string path_str = entry.path().string();
        auto found = tracked_files_.find(path_str);
        if (found != tracked_files_.end()) {
            if (found->second != current_time) {
                found->second = current_time;
                if (actor) actor(path_str, file_status::modified);
            }
        } else {
            tracked_files_[path_str] = current_time;
            if (actor) actor(path_str, file_status::created);
        }
    }
}

void file_watcher::start(const callback_t& actor) {
    running_.store(true, std::memory_order_release);
    while (running_.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(delay_);
        if (!running_.load(std::memory_order_acquire)) {
            break;
        }
        poll_once(actor);
    }
}

void file_watcher::start_async(callback_t actor) {
    stop();
    running_.store(true, std::memory_order_release);
    bg_thread_ = std::thread([this, cb = std::move(actor)]() {
        while (running_.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(delay_);
            if (!running_.load(std::memory_order_acquire)) {
                break;
            }
            poll_once(cb);
        }
    });
}

void file_watcher::stop() noexcept {
    running_.store(false, std::memory_order_release);
    if (bg_thread_.joinable()) {
        if (bg_thread_.get_id() != std::this_thread::get_id()) {
            bg_thread_.join();
        } else {
            bg_thread_.detach();
        }
    }
}

bool file_watcher::exist(const std::string& key) const {
    return tracked_files_.find(key) != tracked_files_.end();
}

} // namespace coral
