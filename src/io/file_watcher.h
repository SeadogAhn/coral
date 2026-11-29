/*!
    \file       file_watcher.h
    \brief      Stoppable C++17 directory file modification monitor
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef CORAL_IO_FILE_WATCHER_H
#define CORAL_IO_FILE_WATCHER_H

#include "types.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <unordered_map>

namespace coral {

class CORAL_API file_watcher {
public:
    using callback_t = std::function<void(const std::string&, file_status)>;

    file_watcher(const std::string& directory_path,
                 std::chrono::duration<int, std::milli> delay);
    ~file_watcher();

    file_watcher(const file_watcher&) = delete;
    file_watcher& operator=(const file_watcher&) = delete;

    //! Blocking watch loop on current thread until stop() is called
    void start(const callback_t& actor);

    //! Start watching asynchronously on an internal background thread
    void start_async(callback_t actor);

    //! Signal the watch loop to stop and join background thread if active
    void stop() noexcept;

    bool is_running() const noexcept { return running_.load(std::memory_order_acquire); }

private:
    void poll_once(const callback_t& actor);
    bool exist(const std::string& key) const;

    std::atomic<bool> running_{false};
    std::string directory_path_;
    std::chrono::duration<int, std::milli> delay_;
    std::unordered_map<std::string, std::filesystem::file_time_type> tracked_files_;
    std::thread bg_thread_;
};

} // namespace coral

#endif // CORAL_IO_FILE_WATCHER_H
