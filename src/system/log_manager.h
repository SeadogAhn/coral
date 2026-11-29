/*!
    \file       log_manager.h
    \brief      Thread-safe rotating & optional async file/stream logger
    \author     seadog.ahn@gmail.com
    \date       2007-2026
*/

#ifndef __CORAL_LOGMGR_H__
#define __CORAL_LOGMGR_H__

#include "platform.h"
#include "utility.h"
#include "variables.h"

#include <cstddef>
#include <ostream>
#include <string>
#include <string_view>

namespace coral {

enum log_level {
    log_level_none = 0,
    log_level_debug = 1,
    log_level_inform = 2,
    log_level_warning = 3,
    log_level_error = 4,
    log_level_fatal = 5
};

inline constexpr const char* log_desc[] = {
    "NONE",
    "DEBUG",
    "INFORM",
    "WARNING",
    "ERROR",
    "FATAL"
};

class CORAL_API log_manager {
public:
    log_manager() = default;
    ~log_manager() = default;
    log_manager(const log_manager&) = delete;
    log_manager& operator=(const log_manager&) = delete;

    //! File logger: writes `<timestamp>,<msg>\n` to `<log_dir>/<pgm_name>.log`
    static void write(const std::string& pgm_name, const std::string& msg);

    //! Leveled file logger: writes `<timestamp> [<LEVEL>] <msg>\n`
    static void write_leveled(const std::string& pgm_name,
                              log_level level,
                              std::string_view msg);

    //! Stream logger (thread-safe, bounds-safe log_desc lookup)
    static void write(std::ostream& os,
                      const std::string& msg,
                      log_level level = log_level_inform);

    //! Runtime configuration controls
    static void set_level(log_level level) noexcept;
    static log_level get_level() noexcept;

    static void set_log_directory(const std::string& dir_path);
    static std::string get_log_directory();

    //! Configure automatic size-based rotation (0 disables rotation; default 50 MiB)
    static void set_max_file_size(size_t max_bytes) noexcept;

    //! Enable/disable echoing file logs to stdout
    static void set_console_output(bool enable) noexcept;

    //! Enable/disable background asynchronous writer queue
    static void enable_async_logging(bool enable);

    //! Flush all open log streams (and drain async queue if active)
    static void flush();

    static int default_log_level;
};

} // namespace coral

#define CORAL_LOG_DEBUG(msg) ::coral::log_manager::write_leveled(::coral::app_name(), ::coral::log_level_debug, (msg))
#define CORAL_LOG_INFO(msg)  ::coral::log_manager::write_leveled(::coral::app_name(), ::coral::log_level_inform, (msg))
#define CORAL_LOG_WARN(msg)  ::coral::log_manager::write_leveled(::coral::app_name(), ::coral::log_level_warning, (msg))
#define CORAL_LOG_ERROR(msg) ::coral::log_manager::write_leveled(::coral::app_name(), ::coral::log_level_error, (msg))

#endif // __CORAL_LOGMGR_H__
