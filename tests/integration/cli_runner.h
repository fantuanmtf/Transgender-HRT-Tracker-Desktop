#pragma once

#if !defined(_WIN32)

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <initializer_list>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace hrt_test {

struct CliResult {
    int exit_code{};
    std::string out;
    std::string err;
};

namespace detail {

inline CliResult run_cli_impl(std::initializer_list<std::string> args, const std::string* input) {
    CliResult result{};
    int out_pipe[2] = {-1, -1};
    int err_pipe[2] = {-1, -1};
    int in_pipe[2] = {-1, -1};
    if (::pipe(out_pipe) != 0 || ::pipe(err_pipe) != 0) return result;
    if (input != nullptr && ::pipe(in_pipe) != 0) {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        return result;
    }
    std::vector<std::string> storage;
    storage.emplace_back(HRT_CLI_PATH);
    for (const std::string& arg : args) storage.push_back(arg);
    std::vector<char*> argv;
    argv.reserve(storage.size() + 1);
    for (std::string& arg : storage) argv.push_back(arg.data());
    argv.push_back(nullptr);
    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        if (input != nullptr) {
            ::close(in_pipe[0]);
            ::close(in_pipe[1]);
        }
        return result;
    }
    if (pid == 0) {
        if (input != nullptr) {
            ::dup2(in_pipe[0], STDIN_FILENO);
            ::close(in_pipe[0]);
            ::close(in_pipe[1]);
        }
        ::dup2(out_pipe[1], STDOUT_FILENO);
        ::dup2(err_pipe[1], STDERR_FILENO);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        ::execv(HRT_CLI_PATH, argv.data());
        ::_exit(127);
    }
    ::close(out_pipe[1]);
    ::close(err_pipe[1]);
    if (input != nullptr) {
        ::close(in_pipe[0]);
        auto old_handler = std::signal(SIGPIPE, SIG_IGN);
        std::size_t offset = 0;
        while (offset < input->size()) {
            const ssize_t written = ::write(in_pipe[1], input->data() + offset, input->size() - offset);
            if (written < 0) {
                if (errno == EINTR) continue;
                break;
            }
            offset += static_cast<std::size_t>(written);
        }
        ::close(in_pipe[1]);
        std::signal(SIGPIPE, old_handler);
    }
    struct pollfd fds[2] = {{out_pipe[0], POLLIN, 0}, {err_pipe[0], POLLIN, 0}};
    bool open_out = true;
    bool open_err = true;
    char buffer[4096];
    while (open_out || open_err) {
        fds[0].fd = open_out ? out_pipe[0] : -1;
        fds[1].fd = open_err ? err_pipe[0] : -1;
        const int ready = ::poll(fds, 2, -1);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < 2; ++i) {
            if (fds[i].fd < 0 || (fds[i].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
            const ssize_t count = ::read(fds[i].fd, buffer, sizeof buffer);
            if (count > 0) {
                (i == 0 ? result.out : result.err).append(buffer, static_cast<std::size_t>(count));
            } else if (count == 0 || (count < 0 && errno != EINTR)) {
                if (i == 0) open_out = false;
                else open_err = false;
            }
        }
    }
    ::close(out_pipe[0]);
    ::close(err_pipe[0]);
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    result.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 127;
    return result;
}

}  // namespace detail

inline CliResult run_cli(std::initializer_list<std::string> args) {
    return detail::run_cli_impl(args, nullptr);
}

inline CliResult run_cli_with_input(std::initializer_list<std::string> args, std::string_view input) {
    const std::string owned(input);
    return detail::run_cli_impl(args, &owned);
}

}  // namespace hrt_test

#endif
