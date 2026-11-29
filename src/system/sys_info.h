/*!
    \file       sys_info.h
    \brief      Runtime host CPU, RAM, process RSS, and path diagnostics
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_SYSTEM_SYS_INFO_H
#define CORAL_SYSTEM_SYS_INFO_H

#include "platform.h"

#include <cstdint>
#include <string>

namespace coral {

struct memory_stats_t {
    uint64_t total_physical_bytes = 0;
    uint64_t available_physical_bytes = 0;
    uint64_t process_rss_bytes = 0;
};

CORAL_API unsigned int cpu_core_count() noexcept;
CORAL_API memory_stats_t query_memory_stats() noexcept;
CORAL_API uint64_t total_memory_bytes() noexcept;
CORAL_API uint64_t available_memory_bytes() noexcept;
CORAL_API uint64_t process_rss_bytes() noexcept;
CORAL_API std::string os_name();
CORAL_API std::string executable_path();
CORAL_API std::string current_working_dir();

} // namespace coral

#endif // CORAL_SYSTEM_SYS_INFO_H
