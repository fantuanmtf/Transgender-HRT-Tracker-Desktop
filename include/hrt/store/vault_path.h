#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>

#include "hrt/base/result.h"

namespace hrt {

inline Result<std::filesystem::path> default_vault_path() {
#ifdef _WIN32
    const char* local = std::getenv("LOCALAPPDATA");
    if (local == nullptr || *local == '\0') {
        return Result<std::filesystem::path>::err(ErrorCode::io_error, "LOCALAPPDATA is not set");
    }
    const std::filesystem::path root(local);
    if (!root.is_absolute()) {
        return Result<std::filesystem::path>::err(ErrorCode::io_error,
                                                  "LOCALAPPDATA is not an absolute path");
    }
    return Result<std::filesystem::path>::ok(root / "hrt" / "vault.json");
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg != nullptr && *xdg != '\0') {
        const std::filesystem::path xdg_path(xdg);
        if (xdg_path.is_absolute()) {
            return Result<std::filesystem::path>::ok(xdg_path / "hrt" / "vault.json");
        }
    }
    const char* home = std::getenv("HOME");
    if (home == nullptr || *home == '\0') {
        return Result<std::filesystem::path>::err(ErrorCode::io_error, "HOME is not set");
    }
    const std::filesystem::path home_path(home);
    if (!home_path.is_absolute()) {
        return Result<std::filesystem::path>::err(ErrorCode::io_error,
                                                  "HOME is not an absolute path");
    }
    return Result<std::filesystem::path>::ok(home_path / ".local" / "share" / "hrt" / "vault.json");
#endif
}

}  // namespace hrt
