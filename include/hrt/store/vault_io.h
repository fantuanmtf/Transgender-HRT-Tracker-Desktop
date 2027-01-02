#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "hrt/base/result.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace hrt {

inline Result<std::string> read_text_file(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        return Result<std::string>::err(ErrorCode::io_error,
                                        "cannot read vault file: " + path.string());
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return Result<std::string>::err(ErrorCode::io_error,
                                        "cannot open vault file: " + path.string());
    }
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad()) {
        return Result<std::string>::err(ErrorCode::io_error,
                                        "error while reading vault file: " + path.string());
    }
    return Result<std::string>::ok(std::move(text));
}

namespace io_detail {

inline Status ensure_parent_directory(const std::filesystem::path& parent) {
    std::error_code ec;
    const bool existed = std::filesystem::exists(parent, ec);
    if (ec) {
        return Status::err(ErrorCode::io_error, "cannot inspect vault directory: " + parent.string());
    }
    if (!existed) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            return Status::err(ErrorCode::io_error, "cannot create vault directory: " + parent.string());
        }
#ifndef _WIN32
        (void)::chmod(parent.c_str(), 0700);
#endif
    }
    return Status::ok(std::monostate{});
}

}  // namespace io_detail

#ifndef _WIN32

inline Status write_text_file_atomic(const std::filesystem::path& path, std::string_view bytes) {
    if (path.filename().empty()) {
        return Status::err(ErrorCode::io_error, "vault path has no file name");
    }
    std::filesystem::path parent = path.parent_path();
    if (parent.empty()) parent = ".";
    const Status parent_status = io_detail::ensure_parent_directory(parent);
    if (!parent_status.ok()) return parent_status;

    const std::string base_name = path.filename().string();
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    int fd = -1;
    std::filesystem::path temp;
    for (int attempt = 0; attempt < 100; ++attempt) {
        temp = parent / (base_name + ".tmp." + std::to_string(::getpid()) + "." +
                         std::to_string(ticks) + "." + std::to_string(attempt));
        fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd >= 0) break;
        if (errno != EEXIST) {
            return Status::err(ErrorCode::io_error, "cannot create temporary vault file");
        }
        fd = -1;
    }
    if (fd < 0) {
        return Status::err(ErrorCode::io_error, "cannot create unique temporary vault file");
    }

    auto cleanup = [&]() {
        if (fd >= 0) {
            (void)::close(fd);
            fd = -1;
        }
        (void)::unlink(temp.c_str());
    };

    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const ssize_t written = ::write(fd, bytes.data() + offset, bytes.size() - offset);
        if (written < 0) {
            if (errno == EINTR) continue;
            cleanup();
            return Status::err(ErrorCode::io_error, "cannot write temporary vault file");
        }
        if (written == 0) {
            cleanup();
            return Status::err(ErrorCode::io_error, "short write to temporary vault file");
        }
        offset += static_cast<std::size_t>(written);
    }
    if (::fchmod(fd, 0600) != 0 || ::fsync(fd) != 0) {
        cleanup();
        return Status::err(ErrorCode::io_error, "cannot flush temporary vault file");
    }
    if (::close(fd) != 0) {
        fd = -1;
        (void)::unlink(temp.c_str());
        return Status::err(ErrorCode::io_error, "cannot close temporary vault file");
    }
    fd = -1;
    if (::rename(temp.c_str(), path.c_str()) != 0) {
        const int saved_errno = errno;
        (void)::unlink(temp.c_str());
        return Status::err(ErrorCode::io_error,
                           std::string("cannot replace vault file: ") + std::strerror(saved_errno));
    }
    const int dir_fd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
    if (dir_fd >= 0) {
        (void)::fsync(dir_fd);
        (void)::close(dir_fd);
    }
    return Status::ok(std::monostate{});
}

#else

inline Status write_text_file_atomic(const std::filesystem::path& path, std::string_view bytes) {
    if (path.filename().empty()) {
        return Status::err(ErrorCode::io_error, "vault path has no file name");
    }
    std::filesystem::path parent = path.parent_path();
    if (parent.empty()) parent = ".";
    const Status parent_status = io_detail::ensure_parent_directory(parent);
    if (!parent_status.ok()) return parent_status;

    const std::wstring base_name = path.filename().wstring();
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    HANDLE handle = INVALID_HANDLE_VALUE;
    std::filesystem::path temp;
    for (int attempt = 0; attempt < 100; ++attempt) {
        temp = parent / (base_name + L".tmp." + std::to_wstring(::GetCurrentProcessId()) + L"." +
                         std::to_wstring(ticks) + L"." + std::to_wstring(attempt));
        handle = ::CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE) break;
        if (::GetLastError() != ERROR_FILE_EXISTS) {
            return Status::err(ErrorCode::io_error, "cannot create temporary vault file");
        }
    }
    if (handle == INVALID_HANDLE_VALUE) {
        return Status::err(ErrorCode::io_error, "cannot create unique temporary vault file");
    }

    auto cleanup = [&]() {
        if (handle != INVALID_HANDLE_VALUE) {
            (void)::CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
        (void)::DeleteFileW(temp.c_str());
    };

    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t remaining = bytes.size() - offset;
        const DWORD chunk = static_cast<DWORD>(
            remaining > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : remaining);
        DWORD written = 0;
        if (!::WriteFile(handle, bytes.data() + offset, chunk, &written, nullptr)) {
            cleanup();
            return Status::err(ErrorCode::io_error, "cannot write temporary vault file");
        }
        if (written == 0) {
            cleanup();
            return Status::err(ErrorCode::io_error, "short write to temporary vault file");
        }
        offset += static_cast<std::size_t>(written);
    }
    if (!::FlushFileBuffers(handle)) {
        cleanup();
        return Status::err(ErrorCode::io_error, "cannot flush temporary vault file");
    }
    if (!::CloseHandle(handle)) {
        handle = INVALID_HANDLE_VALUE;
        (void)::DeleteFileW(temp.c_str());
        return Status::err(ErrorCode::io_error, "cannot close temporary vault file");
    }
    handle = INVALID_HANDLE_VALUE;
    if (!::MoveFileExW(temp.c_str(), path.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        (void)::DeleteFileW(temp.c_str());
        return Status::err(ErrorCode::io_error, "cannot replace vault file");
    }
    return Status::ok(std::monostate{});
}

#endif

inline Status write_bytes_atomic(const std::filesystem::path& path, std::string_view bytes) {
    return write_text_file_atomic(path, bytes);
}

}  // namespace hrt
