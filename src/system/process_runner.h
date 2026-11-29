/*!
    \file       process_runner.h
    \brief      Safe cross-platform subprocess execution with stdout/stderr capture & timeout
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_SYSTEM_PROCESS_RUNNER_H
#define CORAL_SYSTEM_PROCESS_RUNNER_H

#include "platform.h"

#include <string>
#include <vector>

namespace coral {

struct process_result {
    int exit_code = -1;
    std::string stdout_text;
    std::string stderr_text;
    bool timed_out = false;

    bool succeeded() const noexcept { return !timed_out && exit_code == 0; }
};

//! Execute an external program without shell interpolation (safe against command injection)
CORAL_API process_result run_process(const std::string& executable,
                                     const std::vector<std::string>& args = {},
                                     int timeout_ms = 0);

} // namespace coral

#endif // CORAL_SYSTEM_PROCESS_RUNNER_H
