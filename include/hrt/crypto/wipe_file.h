#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/wipe.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace hrt {

enum class WipeOutcome { overwritten, quick_format };

namespace wipe_detail {

inline std::string random_suffix() {
    std::uint8_t bytes[8] = {};
    if (hrt_rng_bytes(bytes, sizeof bytes) != HRT_CRYPTO_OK) return "wipe";
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(16);
    for (std::uint8_t b : bytes) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0fU]);
    }
    return out;
}

inline bool is_vault_store_member(const std::string& name, const std::string& base) {
    if (name == base) return true;
    if (name == base + ".bak" || name == base + ".tmp") return true;
    if (name.rfind(base + ".tmp.", 0) == 0) return true;
    if (name.rfind(base + ".bak.", 0) == 0) return true;
    if (name.rfind(base + ".wipe.", 0) == 0) return true;
    return false;
}

#ifndef _WIN32

inline void sync_parent_directory(const std::filesystem::path& path) {
    const std::filesystem::path parent = path.parent_path().empty() ? "." : path.parent_path();
    const int fd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        (void)::fsync(fd);
        (void)::close(fd);
    }
}

inline bool truncate_without_follow(const std::filesystem::path& path) {
    const int fd = ::open(path.c_str(), O_WRONLY | O_TRUNC | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    const bool ok = ::ftruncate(fd, 0) == 0 && ::fsync(fd) == 0;
    (void)::close(fd);
    return ok;
}

inline Result<WipeOutcome> quick_format_file(const std::filesystem::path& path) {
    (void)truncate_without_follow(path);
    const std::filesystem::path parent = path.parent_path().empty() ? "." : path.parent_path();
    const std::filesystem::path alias =
        parent / (path.filename().string() + ".wipe." + random_suffix());
    bool removed = false;
    if (::rename(path.c_str(), alias.c_str()) == 0) {
        removed = ::unlink(alias.c_str()) == 0;
    } else {
        removed = ::unlink(path.c_str()) == 0;
    }
    if (!removed) {
        return Result<WipeOutcome>::err(ErrorCode::io_error, "cannot remove vault file");
    }
    sync_parent_directory(path);
    return Result<WipeOutcome>::ok(WipeOutcome::quick_format);
}

inline Result<WipeOutcome> remove_overwritten_file(const std::filesystem::path& path) {
    const std::filesystem::path parent = path.parent_path().empty() ? "." : path.parent_path();
    const std::filesystem::path alias =
        parent / (path.filename().string() + ".wipe." + random_suffix());
    bool removed = false;
    if (::rename(path.c_str(), alias.c_str()) == 0) {
        removed = ::unlink(alias.c_str()) == 0;
    } else {
        removed = ::unlink(path.c_str()) == 0;
    }
    if (!removed) {
        return Result<WipeOutcome>::err(ErrorCode::io_error, "cannot remove overwritten vault file");
    }
    sync_parent_directory(path);
    return Result<WipeOutcome>::ok(WipeOutcome::overwritten);
}

#endif

}  // namespace wipe_detail

inline Result<WipeOutcome> wipe_file_in_place(const std::filesystem::path& path) {
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(path, ec);
    if (ec || !std::filesystem::exists(status)) {
        return Result<WipeOutcome>::err(ErrorCode::io_error, "vault file does not exist");
    }
    if (std::filesystem::is_symlink(status)) {
        return Result<WipeOutcome>::err(ErrorCode::invalid_argument, "refusing to wipe a symlink");
    }
    if (!std::filesystem::is_regular_file(status)) {
        return Result<WipeOutcome>::err(ErrorCode::invalid_argument,
                                        "refusing to wipe a non-regular file");
    }

#ifdef _WIN32
    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (!::DeleteFileW(path.c_str())) {
            return Result<WipeOutcome>::err(ErrorCode::io_error, "cannot remove vault file");
        }
        return Result<WipeOutcome>::ok(WipeOutcome::quick_format);
    }
    LARGE_INTEGER size{};
    if (!::GetFileSizeEx(handle, &size) || size.QuadPart < 0) {
        (void)::CloseHandle(handle);
        if (!::DeleteFileW(path.c_str())) {
            return Result<WipeOutcome>::err(ErrorCode::io_error, "cannot remove vault file");
        }
        return Result<WipeOutcome>::ok(WipeOutcome::quick_format);
    }
    std::uint8_t buffer[4096] = {};
    std::uint64_t remaining = static_cast<std::uint64_t>(size.QuadPart);
    bool overwrite_ok = true;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(
            remaining > sizeof buffer ? sizeof buffer : remaining);
        if (hrt_rng_bytes(buffer, chunk) != HRT_CRYPTO_OK) {
            overwrite_ok = false;
            break;
        }
        DWORD written = 0;
        if (!::WriteFile(handle, buffer, chunk, &written, nullptr) || written != chunk) {
            overwrite_ok = false;
            break;
        }
        remaining -= chunk;
    }
    if (overwrite_ok && ::FlushFileBuffers(handle)) {
        LARGE_INTEGER zero{};
        if (::SetFilePointerEx(handle, zero, nullptr, FILE_BEGIN) && ::SetEndOfFile(handle) &&
            ::FlushFileBuffers(handle)) {
            (void)::CloseHandle(handle);
            const std::filesystem::path parent =
                path.parent_path().empty() ? "." : path.parent_path();
            const std::filesystem::path alias =
                parent / (path.filename().string() + ".wipe." + wipe_detail::random_suffix());
            bool removed = false;
            if (::MoveFileExW(path.c_str(), alias.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                removed = ::DeleteFileW(alias.c_str()) != 0;
            } else {
                removed = ::DeleteFileW(path.c_str()) != 0;
            }
            hrt_secure_zero(buffer, sizeof buffer);
            if (!removed) {
                return Result<WipeOutcome>::err(ErrorCode::io_error,
                                                "cannot remove overwritten vault file");
            }
            return Result<WipeOutcome>::ok(WipeOutcome::overwritten);
        }
    }
    hrt_secure_zero(buffer, sizeof buffer);
    (void)::CloseHandle(handle);
    if (!::DeleteFileW(path.c_str())) {
        return Result<WipeOutcome>::err(ErrorCode::io_error, "cannot remove vault file");
    }
    return Result<WipeOutcome>::ok(WipeOutcome::quick_format);
#else
    const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return wipe_detail::quick_format_file(path);
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        (void)::close(fd);
        return Result<WipeOutcome>::err(ErrorCode::invalid_argument,
                                        "refusing to wipe a non-regular file");
    }
    std::uint8_t buffer[4096] = {};
    std::uint64_t remaining = st.st_size > 0 ? static_cast<std::uint64_t>(st.st_size) : 0;
    bool overwrite_ok = true;
    while (remaining > 0) {
        const std::size_t chunk =
            remaining > sizeof buffer ? sizeof buffer : static_cast<std::size_t>(remaining);
        if (hrt_rng_bytes(buffer, chunk) != HRT_CRYPTO_OK) {
            overwrite_ok = false;
            break;
        }
        std::size_t written_total = 0;
        while (written_total < chunk) {
            const ssize_t written =
                ::write(fd, buffer + written_total, chunk - written_total);
            if (written < 0) {
                if (errno == EINTR) continue;
                overwrite_ok = false;
                break;
            }
            if (written == 0) {
                overwrite_ok = false;
                break;
            }
            written_total += static_cast<std::size_t>(written);
        }
        if (!overwrite_ok) break;
        remaining -= chunk;
    }
    hrt_secure_zero(buffer, sizeof buffer);
    if (!overwrite_ok || ::fsync(fd) != 0 || ::ftruncate(fd, 0) != 0 || ::fsync(fd) != 0) {
        (void)::close(fd);
        return wipe_detail::quick_format_file(path);
    }
    (void)::close(fd);
    return wipe_detail::remove_overwritten_file(path);
#endif
}

inline Result<WipeOutcome> wipe_vault_store(const std::filesystem::path& path) {
    const std::filesystem::path parent = path.parent_path().empty() ? "." : path.parent_path();
    const std::string base = path.filename().string();
    if (base.empty()) {
        return Result<WipeOutcome>::err(ErrorCode::invalid_argument, "vault path has no file name");
    }
    std::error_code ec;
    std::filesystem::directory_iterator it(parent, ec);
    if (ec) {
        return Result<WipeOutcome>::err(ErrorCode::io_error, "cannot inspect vault store directory");
    }
    std::vector<std::filesystem::path> targets;
    for (const auto& entry : it) {
        const std::string name = entry.path().filename().string();
        if (wipe_detail::is_vault_store_member(name, base)) targets.push_back(entry.path());
    }
    if (targets.empty()) {
        return Result<WipeOutcome>::err(ErrorCode::not_found, "vault store has no files");
    }
    bool any_overwritten = false;
    Error first_error{ErrorCode::internal, ""};
    bool has_error = false;
    for (const auto& target : targets) {
        const auto result = wipe_file_in_place(target);
        if (!result.ok()) {
            if (!has_error) {
                first_error = result.error();
                has_error = true;
            }
            continue;
        }
        if (result.value() == WipeOutcome::overwritten) any_overwritten = true;
    }
    if (has_error) return Result<WipeOutcome>::err(first_error.code, first_error.message);
    return Result<WipeOutcome>::ok(any_overwritten ? WipeOutcome::overwritten
                                                   : WipeOutcome::quick_format);
}

}  // namespace hrt
