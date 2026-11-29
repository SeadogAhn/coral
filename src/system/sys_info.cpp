/*!
    \file       sys_info.cpp
    \brief      Runtime host CPU, RAM, process RSS, and path diagnostics implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "sys_info.h"

#include <filesystem>
#include <fstream>
#include <thread>

#if defined(CORAL_OS_WINDOWS)
    #include <windows.h>
    #include <psapi.h>
#elif defined(CORAL_OS_LINUX)
    #include <sys/sysinfo.h>
    #include <unistd.h>
#elif defined(CORAL_OS_MACOS)
    #include <mach/mach.h>
    #include <mach-o/dyld.h>
    #include <sys/sysctl.h>
    #include <unistd.h>
#endif

namespace coral {

unsigned int cpu_core_count() noexcept {
    const unsigned int n = std::thread::hardware_concurrency();
    return n > 0 ? n : 1u;
}

memory_stats_t query_memory_stats() noexcept {
    memory_stats_t stats{};
#if defined(CORAL_OS_WINDOWS)
    MEMORYSTATUSEX mem_info{};
    mem_info.dwLength = sizeof(mem_info);
    if (::GlobalMemoryStatusEx(&mem_info)) {
        stats.total_physical_bytes = mem_info.ullTotalPhys;
        stats.available_physical_bytes = mem_info.ullAvailPhys;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    if (::GetProcessMemoryInfo(::GetCurrentProcess(), &pmc, sizeof(pmc))) {
        stats.process_rss_bytes = static_cast<uint64_t>(pmc.WorkingSetSize);
    }
#elif defined(CORAL_OS_LINUX)
    struct sysinfo si{};
    if (::sysinfo(&si) == 0) {
        const uint64_t unit = si.mem_unit > 0 ? si.mem_unit : 1;
        stats.total_physical_bytes = static_cast<uint64_t>(si.totalram) * unit;
        stats.available_physical_bytes = static_cast<uint64_t>(si.freeram + si.bufferram) * unit;
    }
    // Prefer MemAvailable from /proc/meminfo when available
    std::ifstream meminfo("/proc/meminfo");
    std::string label;
    uint64_t kb = 0;
    std::string unit_str;
    while (meminfo >> label >> kb >> unit_str) {
        if (label == "MemAvailable:") {
            stats.available_physical_bytes = kb * 1024ull;
            break;
        }
    }
    std::ifstream statm("/proc/self/statm");
    uint64_t total_pages = 0, rss_pages = 0;
    if (statm >> total_pages >> rss_pages) {
        const long page_sz = ::sysconf(_SC_PAGESIZE);
        if (page_sz > 0) {
            stats.process_rss_bytes = rss_pages * static_cast<uint64_t>(page_sz);
        }
    }
#elif defined(CORAL_OS_MACOS)
    int mib[2] = {CTL_HW, HW_MEMSIZE};
    uint64_t total_mem = 0;
    size_t len = sizeof(total_mem);
    if (::sysctl(mib, 2, &total_mem, &len, nullptr, 0) == 0) {
        stats.total_physical_bytes = total_mem;
    }
    mach_task_basic_info info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (::task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                    reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
        stats.process_rss_bytes = info.resident_size;
    }
#endif
    return stats;
}

uint64_t total_memory_bytes() noexcept { return query_memory_stats().total_physical_bytes; }
uint64_t available_memory_bytes() noexcept { return query_memory_stats().available_physical_bytes; }
uint64_t process_rss_bytes() noexcept { return query_memory_stats().process_rss_bytes; }

std::string os_name() {
    return std::string(CORAL_BUILD_SYSTEM_NAME) + " (" + CORAL_BUILD_PROCESSOR + ")";
}

std::string executable_path() {
#if defined(CORAL_OS_WINDOWS)
    wchar_t wbuf[MAX_PATH] = {0};
    const DWORD len = ::GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    if (len > 0) {
        return std::filesystem::path(wbuf).generic_string();
    }
#elif defined(CORAL_OS_LINUX)
    char buf[4096] = {0};
    const ssize_t len = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        return std::string(buf);
    }
#elif defined(CORAL_OS_MACOS)
    uint32_t sz = 4096;
    std::string buf(sz, '\0');
    if (::_NSGetExecutablePath(&buf[0], &sz) == 0) {
        return std::string(buf.c_str());
    }
#endif
    return {};
}

std::string current_working_dir() {
    std::error_code ec;
    auto p = std::filesystem::current_path(ec);
    return ec ? std::string(".") : p.generic_string();
}

} // namespace coral
