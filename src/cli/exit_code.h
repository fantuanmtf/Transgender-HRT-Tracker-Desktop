#pragma once

#include "hrt/base/result.h"

namespace hrt::cli {

enum class ExitCode : int { ok = 0, usage = 2, data = 3, io = 4, internal = 5 };

inline int exit_code_for(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::invalid_argument:
        case ErrorCode::out_of_range:
        case ErrorCode::not_found:
        case ErrorCode::corrupt_data:
        case ErrorCode::unsupported:
            return static_cast<int>(ExitCode::data);
        case ErrorCode::io_error:
            return static_cast<int>(ExitCode::io);
        case ErrorCode::internal:
        default:
            return static_cast<int>(ExitCode::internal);
    }
}

}  // namespace hrt::cli
