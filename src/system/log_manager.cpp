/*!
    \file       log_manager.cpp
    \brief      Thread-safe rotating & optional async file/stream logger implementation
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#include "log_manager.h"
#include "blocking_queue.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace coral {

namespace fs = std::filesystem;

int log_manager::default_log_level = log_level_none;

namespace {

const char* level_to_cstr(log_level lv) noexcept {
    const int idx = static_cast<int>(lv);
    if (idx >= 0 && idx <= static_cast<int>(log_level_fatal)) {
        return log_desc[idx];
    }
    return "UNKNOWN";
}

struct async_record {
    std::string file_path;
    std::string line;
    bool flush_request = false;
};

class logger_backend {
public:
    static logger_backend& instance() {
        static logger_backend inst;
        return inst;
    }

    ~logger_backend() {
        set_async(false);
        std::lock_guard<std::mutex> lock(file_mtx_);
        streams_.clear();
    }

    void set_log_dir(const std::string& dir) {
        std::lock_guard<std::mutex> lock(cfg_mtx_);
        custom_log_dir_ = dir;
        if (!custom_log_dir_.empty()) {
            const char back = custom_log_dir_.back();
            if (back != '/' && back != '\\') {
                custom_log_dir_.push_back('/');
            }
        }
    }

    std::string log_dir() const {
        std::lock_guard<std::mutex> lock(cfg_mtx_);
        return custom_log_dir_.empty() ? coral::dir_log() : custom_log_dir_;
    }

    void set_max_bytes(size_t bytes) noexcept {
        max_file_bytes_.store(bytes, std::memory_order_release);
    }

    void set_console(bool on) noexcept {
        console_echo_.store(on, std::memory_order_release);
    }

    void set_async(bool enable) {
        std::lock_guard<std::mutex> lock(async_ctrl_mtx_);
        if (enable && !async_enabled_.load(std::memory_order_acquire)) {
            queue_ = std::make_unique<blocking_queue<async_record>>(65536);
            async_enabled_.store(true, std::memory_order_release);
            worker_ = std::thread([this]() { async_loop(); });
        } else if (!enable && async_enabled_.load(std::memory_order_acquire)) {
            async_enabled_.store(false, std::memory_order_release);
            queue_->close();
            if (worker_.joinable()) {
                worker_.join();
            }
            queue_.reset();
        }
    }

    void write_line(const std::string& file_path, std::string line) {
        if (console_echo_.load(std::memory_order_acquire)) {
            std::lock_guard<std::mutex> lk(stream_mtx_);
            std::cout << line;
        }
        if (async_enabled_.load(std::memory_order_acquire) && queue_) {
            if (queue_->push(async_record{file_path, std::move(line), false})) {
                return;
            }
        }
        write_file_sync(file_path, line);
    }

    void write_stream(std::ostream& os, log_level lv, const std::string& msg) {
        std::lock_guard<std::mutex> lk(stream_mtx_);
        os << level_to_cstr(lv) << ':' << msg;
    }

    void flush_all() {
        if (async_enabled_.load(std::memory_order_acquire) && queue_) {
            // Drain by toggling or waiting until queue empties
            while (!queue_->empty()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        std::lock_guard<std::mutex> lock(file_mtx_);
        for (auto& [path, ofs] : streams_) {
            if (ofs && ofs->is_open()) {
                ofs->flush();
            }
        }
    }

private:
    void async_loop() {
        async_record rec;
        while (queue_->pop(rec)) {
            if (!rec.file_path.empty()) {
                write_file_sync(rec.file_path, rec.line);
            }
        }
        std::lock_guard<std::mutex> lock(file_mtx_);
        for (auto& [path, ofs] : streams_) {
            if (ofs && ofs->is_open()) ofs->flush();
        }
    }

    void rotate_if_needed_locked(const std::string& file_path, std::ofstream& ofs) {
        const size_t cap = max_file_bytes_.load(std::memory_order_acquire);
        if (cap == 0) return;

        const auto pos = ofs.tellp();
        if (pos < 0 || static_cast<size_t>(pos) < cap) {
            return;
        }
        ofs.close();
        std::error_code ec;
        const std::string rotated = file_path + "." + datetime_now(time_string_format::number_date_1) + ".bak";
        fs::rename(file_path, rotated, ec);
        ofs.open(file_path, std::ios::out | std::ios::app);
    }

    void write_file_sync(const std::string& file_path, const std::string& line) {
        std::lock_guard<std::mutex> lock(file_mtx_);
        auto& ofs_ptr = streams_[file_path];
        if (!ofs_ptr || !ofs_ptr->is_open()) {
            std::error_code ec;
            const fs::path parent = fs::path(file_path).parent_path();
            if (!parent.empty() && !fs::exists(parent, ec)) {
                fs::create_directories(parent, ec);
            }
            ofs_ptr = std::make_unique<std::ofstream>(file_path, std::ios::out | std::ios::app);
            if (!ofs_ptr->is_open()) {
                throw stream_error("log_manager::write - could not open " + file_path);
            }
        }

        rotate_if_needed_locked(file_path, *ofs_ptr);
        (*ofs_ptr) << line;
        ofs_ptr->flush();
    }

    mutable std::mutex cfg_mtx_;
    std::mutex file_mtx_;
    std::mutex stream_mtx_;
    std::mutex async_ctrl_mtx_;
    std::string custom_log_dir_;
    std::unordered_map<std::string, std::unique_ptr<std::ofstream>> streams_;
    std::atomic<size_t> max_file_bytes_{50ull * 1024ull * 1024ull};
    std::atomic<bool> console_echo_{false};
    std::atomic<bool> async_enabled_{false};
    std::unique_ptr<blocking_queue<async_record>> queue_;
    std::thread worker_;
};

} // namespace

void log_manager::write(const std::string& pgm_name, const std::string& msg) {
    const std::string base = pgm_name.empty() ? app_name() : get_file_name_from_full_path(pgm_name);
    const std::string log_path = logger_backend::instance().log_dir() + base + ".log";
    std::string line = datetime_now() + "," + msg + "\n";
    logger_backend::instance().write_line(log_path, std::move(line));
}

void log_manager::write_leveled(const std::string& pgm_name, log_level level, std::string_view msg) {
    if (static_cast<int>(level) < default_log_level) {
        return;
    }
    const std::string base = pgm_name.empty() ? app_name() : get_file_name_from_full_path(pgm_name);
    const std::string log_path = logger_backend::instance().log_dir() + base + ".log";
    std::string line;
    line.reserve(msg.size() + 40);
    line.append(datetime_now_ms());
    line.append(" [");
    line.append(level_to_cstr(level));
    line.append("] ");
    line.append(msg.data(), msg.size());
    line.push_back('\n');
    logger_backend::instance().write_line(log_path, std::move(line));
}

void log_manager::write(std::ostream& os, const std::string& msg, log_level level) {
    if (static_cast<int>(level) >= default_log_level) {
        logger_backend::instance().write_stream(os, level, msg);
    }
}

void log_manager::set_level(log_level level) noexcept {
    default_log_level = static_cast<int>(level);
}

log_level log_manager::get_level() noexcept {
    return static_cast<log_level>(default_log_level);
}

void log_manager::set_log_directory(const std::string& dir_path) {
    logger_backend::instance().set_log_dir(dir_path);
}

std::string log_manager::get_log_directory() {
    return logger_backend::instance().log_dir();
}

void log_manager::set_max_file_size(size_t max_bytes) noexcept {
    logger_backend::instance().set_max_bytes(max_bytes);
}

void log_manager::set_console_output(bool enable) noexcept {
    logger_backend::instance().set_console(enable);
}

void log_manager::enable_async_logging(bool enable) {
    logger_backend::instance().set_async(enable);
}

void log_manager::flush() {
    logger_backend::instance().flush_all();
}

} // namespace coral
