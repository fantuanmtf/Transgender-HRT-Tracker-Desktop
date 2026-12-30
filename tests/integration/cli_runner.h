#pragma once

#if !defined(_WIN32)

#include <cerrno>
#include <cstdlib>
#include <initializer_list>
#include <poll.h>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#ifndef HRT_CLI_PATH
#error "HRT_CLI_PATH must be defined for CLI integration tests"
#endif

namespace hrt_test {

struct CliResult {
    int exit_code{};
    std::string out;
    std::string err;
};

inline CliResult run_cli(std::initializer_list<std::string> args) {
    int out_pipe[2]{};
    int err_pipe[2]{};
    if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0) {
        return CliResult{127, {}, "pipe failed"};
    }

    std::vector<std::string> storage;
    storage.reserve(args.size() + 1);
    storage.emplace_back(HRT_CLI_PATH);
    for (const std::string& arg : args) storage.push_back(arg);

    const pid_t pid = fork();
    if (pid < 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        return CliResult{127, {}, "fork failed"};
    }
    if (pid == 0) {
        dup2(out_pipe[1], STDOUT_FILENO);
        dup2(err_pipe[1], STDERR_FILENO);
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        std::vector<char*> argv;
        argv.reserve(storage.size() + 1);
        for (std::string& arg : storage) argv.push_back(arg.data());
        argv.push_back(nullptr);
        execv(HRT_CLI_PATH, argv.data());
        _exit(127);
    }

    close(out_pipe[1]);
    close(err_pipe[1]);
    CliResult result;
    int fds[2]{out_pipe[0], err_pipe[0]};
    std::string* outputs[2]{&result.out, &result.err};
    while (fds[0] != -1 || fds[1] != -1) {
        pollfd pfds[2]{};
        nfds_t count = 0;
        int map[2]{-1, -1};
        for (int i = 0; i < 2; ++i) {
            if (fds[i] == -1) continue;
            pfds[count].fd = fds[i];
            pfds[count].events = POLLIN;
            map[count] = i;
            ++count;
        }
        const int ready = poll(pfds, count, -1);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (nfds_t i = 0; i < count; ++i) {
            if ((pfds[i].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
            const int pipe_index = map[i];
            char buffer[4096];
            const ssize_t read_count = read(fds[pipe_index], buffer, sizeof(buffer));
            if (read_count > 0) {
                outputs[pipe_index]->append(buffer, static_cast<std::size_t>(read_count));
            } else if (read_count == 0 || (read_count < 0 && errno != EINTR)) {
                close(fds[pipe_index]);
                fds[pipe_index] = -1;
            }
        }
    }
    for (int fd : fds) {
        if (fd != -1) close(fd);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    result.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 127;
    return result;
}

}  // namespace hrt_test

#endif
