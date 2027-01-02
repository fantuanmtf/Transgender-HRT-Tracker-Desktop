#pragma once

#include <cerrno>
#include <csignal>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/base/result.h"

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace hrt {

struct ProcessResult {
    int exit_code{};
    std::string out;
    std::string err;
};

#ifdef _WIN32
inline Result<ProcessResult> run_process(const std::string&, const std::vector<std::string>&,
                                         std::string_view) {
    return Result<ProcessResult>::err(ErrorCode::unsupported,
                                      "external process execution is not implemented on Windows");
}
#else
namespace process_detail {
inline void close_fd(int& fd) {
    if (fd >= 0) {
        (void)::close(fd);
        fd = -1;
    }
}
}  // namespace process_detail

inline Result<ProcessResult> run_process(const std::string& program,
                                         const std::vector<std::string>& args,
                                         std::string_view stdin_data) {
    using process_detail::close_fd;
    int in_pipe[2] = {-1, -1};
    int out_pipe[2] = {-1, -1};
    int err_pipe[2] = {-1, -1};
    int exec_pipe[2] = {-1, -1};
    auto fail_pipes = [&]() {
        close_fd(in_pipe[0]); close_fd(in_pipe[1]);
        close_fd(out_pipe[0]); close_fd(out_pipe[1]);
        close_fd(err_pipe[0]); close_fd(err_pipe[1]);
        close_fd(exec_pipe[0]); close_fd(exec_pipe[1]);
    };
    if (::pipe(in_pipe) != 0 || ::pipe(out_pipe) != 0 || ::pipe(err_pipe) != 0 ||
        ::pipe(exec_pipe) != 0) {
        fail_pipes();
        return Result<ProcessResult>::err(ErrorCode::io_error, "cannot create process pipes");
    }
    if (::fcntl(exec_pipe[1], F_SETFD, FD_CLOEXEC) != 0) {
        fail_pipes();
        return Result<ProcessResult>::err(ErrorCode::io_error, "cannot configure process pipe");
    }
    std::vector<std::string> storage;
    storage.reserve(args.size() + 1);
    storage.push_back(program);
    for (const std::string& arg : args) storage.push_back(arg);
    std::vector<char*> argv;
    argv.reserve(storage.size() + 1);
    for (std::string& item : storage) argv.push_back(item.data());
    argv.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        fail_pipes();
        return Result<ProcessResult>::err(ErrorCode::io_error, "cannot fork external process");
    }
    if (pid == 0) {
        if (::dup2(in_pipe[0], STDIN_FILENO) < 0 || ::dup2(out_pipe[1], STDOUT_FILENO) < 0 ||
            ::dup2(err_pipe[1], STDERR_FILENO) < 0) {
            _exit(127);
        }
        close_fd(in_pipe[0]); close_fd(in_pipe[1]);
        close_fd(out_pipe[0]); close_fd(out_pipe[1]);
        close_fd(err_pipe[0]); close_fd(err_pipe[1]);
        close_fd(exec_pipe[0]);
        ::execvp(program.c_str(), argv.data());
        const int error = errno;
        (void)::write(exec_pipe[1], &error, sizeof error);
        _exit(127);
    }

    close_fd(in_pipe[0]);
    close_fd(out_pipe[1]);
    close_fd(err_pipe[1]);
    close_fd(exec_pipe[1]);

    int exec_error = 0;
    ssize_t exec_read = 0;
    do {
        exec_read = ::read(exec_pipe[0], &exec_error, sizeof exec_error);
    } while (exec_read < 0 && errno == EINTR);
    close_fd(exec_pipe[0]);
    if (exec_read > 0) {
        close_fd(in_pipe[1]);
        close_fd(out_pipe[0]);
        close_fd(err_pipe[0]);
        int status = 0;
        while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        const ErrorCode code = exec_error == ENOENT ? ErrorCode::not_found : ErrorCode::io_error;
        return Result<ProcessResult>::err(code, "cannot execute external tool: " + program);
    }

    auto old_pipe = std::signal(SIGPIPE, SIG_IGN);
    std::size_t written = 0;
    while (written < stdin_data.size()) {
        const ssize_t n = ::write(in_pipe[1], stdin_data.data() + written, stdin_data.size() - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        written += static_cast<std::size_t>(n);
    }
    close_fd(in_pipe[1]);
    std::signal(SIGPIPE, old_pipe);

    ProcessResult result{};
    struct pollfd fds[2] = {{out_pipe[0], POLLIN, 0}, {err_pipe[0], POLLIN, 0}};
    bool open_fd[2] = {true, true};
    constexpr std::size_t kOutputCap = 1U << 20;
    char buffer[4096];
    while (open_fd[0] || open_fd[1]) {
        fds[0].fd = open_fd[0] ? out_pipe[0] : -1;
        fds[1].fd = open_fd[1] ? err_pipe[0] : -1;
        const int ready = ::poll(fds, 2, -1);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < 2; ++i) {
            if (!open_fd[i] || (fds[i].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
            const ssize_t n = ::read(fds[i].fd, buffer, sizeof buffer);
            if (n > 0) {
                std::string& target = i == 0 ? result.out : result.err;
                if (target.size() < kOutputCap) {
                    const std::size_t room = kOutputCap - target.size();
                    target.append(buffer, static_cast<std::size_t>(n) < room
                                               ? static_cast<std::size_t>(n)
                                               : room);
                }
            } else if (n == 0 || (n < 0 && errno != EINTR)) {
                open_fd[i] = false;
            }
        }
    }
    close_fd(out_pipe[0]);
    close_fd(err_pipe[0]);
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) result.exit_code = 128 + WTERMSIG(status);
    else result.exit_code = 127;
    return Result<ProcessResult>::ok(std::move(result));
}
#endif

}  // namespace hrt
