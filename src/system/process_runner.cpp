/*!
    \file       process_runner.cpp
    \brief      Cross-platform subprocess execution implementation
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#include "process_runner.h"
#include "exception.h"

#include <chrono>
#include <thread>

#if defined(CORAL_OS_WINDOWS)
    #include <windows.h>
#else
    #include <cerrno>
    #include <csignal>
    #include <fcntl.h>
    #include <poll.h>
    #include <sys/wait.h>
    #include <unistd.h>
#endif

namespace coral {

#if defined(CORAL_OS_WINDOWS)

namespace {
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int needed = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], needed);
    return out;
}

std::wstring quote_win_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring quoted = L"\"";
    for (auto it = arg.begin();; ++it) {
        size_t backslashes = 0;
        while (it != arg.end() && *it == L'\\') {
            ++it;
            ++backslashes;
        }
        if (it == arg.end()) {
            quoted.append(backslashes * 2, L'\\');
            break;
        } else if (*it == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(L'"');
        } else {
            quoted.append(backslashes, L'\\');
            quoted.push_back(*it);
        }
    }
    quoted.push_back(L'"');
    return quoted;
}

void drain_pipe_handle(HANDLE h, std::string& target) {
    char buf[4096];
    DWORD bytes_read = 0;
    while (::ReadFile(h, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
        target.append(buf, bytes_read);
    }
}
} // namespace

process_result run_process(const std::string& executable,
                           const std::vector<std::string>& args,
                           int timeout_ms) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE out_read = nullptr, out_write = nullptr;
    HANDLE err_read = nullptr, err_write = nullptr;
    if (!::CreatePipe(&out_read, &out_write, &sa, 0) ||
        !::CreatePipe(&err_read, &err_write, &sa, 0)) {
        if (out_read) ::CloseHandle(out_read);
        if (out_write) ::CloseHandle(out_write);
        throw process_error("Failed to create pipes for subprocess");
    }

    ::SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);
    ::SetHandleInformation(err_read, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmdline = quote_win_arg(utf8_to_wide(executable));
    for (const auto& a : args) {
        cmdline.push_back(L' ');
        cmdline += quote_win_arg(utf8_to_wide(a));
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out_write;
    si.hStdError  = err_write;
    si.hStdInput  = ::GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutable_cmd(cmdline.begin(), cmdline.end());
    mutable_cmd.push_back(L'\0');

    const BOOL started = ::CreateProcessW(
        nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);

    ::CloseHandle(out_write);
    ::CloseHandle(err_write);

    if (!started) {
        ::CloseHandle(out_read);
        ::CloseHandle(err_read);
        throw process_error("Failed to launch process: " + executable);
    }

    process_result res;
    std::thread t_out([&]() { drain_pipe_handle(out_read, res.stdout_text); });
    std::thread t_err([&]() { drain_pipe_handle(err_read, res.stderr_text); });

    const DWORD wait_dur = (timeout_ms > 0) ? static_cast<DWORD>(timeout_ms) : INFINITE;
    const DWORD wait_rc = ::WaitForSingleObject(pi.hProcess, wait_dur);
    if (wait_rc == WAIT_TIMEOUT) {
        res.timed_out = true;
        ::TerminateProcess(pi.hProcess, 124);
        ::WaitForSingleObject(pi.hProcess, 2000);
    }

    DWORD code = 0;
    if (::GetExitCodeProcess(pi.hProcess, &code)) {
        res.exit_code = static_cast<int>(code);
    }

    t_out.join();
    t_err.join();

    ::CloseHandle(out_read);
    ::CloseHandle(err_read);
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return res;
}

#else

process_result run_process(const std::string& executable,
                           const std::vector<std::string>& args,
                           int timeout_ms) {
    int out_pipe[2] = {-1, -1};
    int err_pipe[2] = {-1, -1};
    if (::pipe(out_pipe) != 0 || ::pipe(err_pipe) != 0) {
        if (out_pipe[0] >= 0) { ::close(out_pipe[0]); ::close(out_pipe[1]); }
        throw process_error("Failed to create pipes for subprocess");
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(out_pipe[0]); ::close(out_pipe[1]);
        ::close(err_pipe[0]); ::close(err_pipe[1]);
        throw process_error("fork() failed for: " + executable);
    }

    if (pid == 0) {
        ::dup2(out_pipe[1], STDOUT_FILENO);
        ::dup2(err_pipe[1], STDERR_FILENO);
        ::close(out_pipe[0]); ::close(out_pipe[1]);
        ::close(err_pipe[0]); ::close(err_pipe[1]);

        std::vector<char*> argv_ptrs;
        argv_ptrs.reserve(args.size() + 2);
        argv_ptrs.push_back(const_cast<char*>(executable.c_str()));
        for (const auto& a : args) {
            argv_ptrs.push_back(const_cast<char*>(a.c_str()));
        }
        argv_ptrs.push_back(nullptr);

        ::execvp(executable.c_str(), argv_ptrs.data());
        ::_exit(127);
    }

    ::close(out_pipe[1]);
    ::close(err_pipe[1]);

    ::fcntl(out_pipe[0], F_SETFL, ::fcntl(out_pipe[0], F_GETFL) | O_NONBLOCK);
    ::fcntl(err_pipe[0], F_SETFL, ::fcntl(err_pipe[0], F_GETFL) | O_NONBLOCK);

    process_result res;
    const auto start = std::chrono::steady_clock::now();
    bool out_open = true, err_open = true;

    auto read_fd = [](int fd, std::string& dst, bool& is_open) {
        char buf[4096];
        while (true) {
            const ssize_t n = ::read(fd, buf, sizeof(buf));
            if (n > 0) {
                dst.append(buf, static_cast<size_t>(n));
            } else if (n == 0) {
                is_open = false;
                break;
            } else {
                if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                    is_open = false;
                }
                break;
            }
        }
    };

    while (out_open || err_open) {
        int poll_ms = 50;
        if (timeout_ms > 0) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (elapsed >= timeout_ms) {
                res.timed_out = true;
                ::kill(pid, SIGKILL);
                break;
            }
            const int rem = timeout_ms - static_cast<int>(elapsed);
            if (rem < poll_ms) poll_ms = rem;
        }

        struct pollfd fds[2]{};
        fds[0].fd = out_open ? out_pipe[0] : -1;
        fds[0].events = POLLIN;
        fds[1].fd = err_open ? err_pipe[0] : -1;
        fds[1].events = POLLIN;

        ::poll(fds, 2, poll_ms);
        if (out_open) read_fd(out_pipe[0], res.stdout_text, out_open);
        if (err_open) read_fd(err_pipe[0], res.stderr_text, err_open);
    }

    ::close(out_pipe[0]);
    ::close(err_pipe[0]);

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(status)) {
        res.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        res.exit_code = 128 + WTERMSIG(status);
    }
    if (res.exit_code == 127 && res.stdout_text.empty()) {
        throw process_error("Executable not found or failed to exec: " + executable);
    }
    return res;
}

#endif

} // namespace coral
