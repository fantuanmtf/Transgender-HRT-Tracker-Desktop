#include "io/password.h"

#include <cstddef>

#include "hrt/crypto/wipe.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace hrt::cli {
namespace {

constexpr std::size_t kMaxInputBytes = 1024;

struct EchoGuard {
    bool changed = false;
#ifndef _WIN32
    termios saved{};
#else
    HANDLE handle = INVALID_HANDLE_VALUE;
    DWORD saved_mode = 0;
#endif
    EchoGuard() {
#ifndef _WIN32
        if (::isatty(STDIN_FILENO)) {
            if (::tcgetattr(STDIN_FILENO, &saved) == 0) {
                termios next = saved;
                next.c_lflag &= ~static_cast<tcflag_t>(ECHO);
                if (::tcsetattr(STDIN_FILENO, TCSANOW, &next) == 0) changed = true;
            }
        }
#else
        handle = ::GetStdHandle(STD_INPUT_HANDLE);
        if (handle != INVALID_HANDLE_VALUE && ::GetConsoleMode(handle, &saved_mode)) {
            DWORD next = saved_mode & ~static_cast<DWORD>(ENABLE_ECHO_INPUT);
            if (::SetConsoleMode(handle, next)) changed = true;
        }
#endif
    }
    ~EchoGuard() {
        if (!changed) return;
#ifndef _WIN32
        (void)::tcsetattr(STDIN_FILENO, TCSANOW, &saved);
#else
        (void)::SetConsoleMode(handle, saved_mode);
#endif
    }
    EchoGuard(const EchoGuard&) = delete;
    EchoGuard& operator=(const EchoGuard&) = delete;
};

Result<std::string> read_bounded_line(std::istream& in, std::ostream& out, std::string_view prompt,
                                      bool echo_prompt_suffix) {
    if (!prompt.empty()) {
        out << prompt;
        out.flush();
    }
    std::string value;
    bool too_long = false;
    char ch = 0;
    bool saw_any = false;
    while (in.get(ch)) {
        saw_any = true;
        if (ch == '\n') break;
        if (value.size() >= kMaxInputBytes) {
            too_long = true;
            continue;
        }
        value.push_back(ch);
    }
    if (in.bad()) {
        hrt_secure_zero(value.data(), value.size());
        return Result<std::string>::err(ErrorCode::io_error, "failed to read input");
    }
    if (!saw_any && in.eof() && value.empty()) {
        return Result<std::string>::err(ErrorCode::io_error, "unexpected end of input");
    }
    if (!value.empty() && value.back() == '\r') value.pop_back();
    if (too_long) {
        hrt_secure_zero(value.data(), value.size());
        return Result<std::string>::err(ErrorCode::out_of_range, "input is too long");
    }
    if (echo_prompt_suffix) {
        out << '\n';
        out.flush();
    }
    return Result<std::string>::ok(std::move(value));
}

}  // namespace

Result<std::string> read_line(std::istream& in, std::ostream& out, std::string_view prompt) {
    return read_bounded_line(in, out, prompt, false);
}

Result<std::string> read_password(std::istream& in, std::ostream& out, std::string_view prompt) {
    EchoGuard guard;
    return read_bounded_line(in, out, prompt, true);
}

}  // namespace hrt::cli
