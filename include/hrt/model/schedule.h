#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/base/time.h"

namespace hrt {

inline constexpr std::size_t kMaxScheduleEvents = 10000;

inline Result<std::vector<Instant>> expand_schedule(Instant start, Duration every, std::uint32_t count) {
    if (every.seconds <= 0) {
        return Result<std::vector<Instant>>::err(ErrorCode::invalid_argument, "schedule interval must be positive");
    }
    if (count == 0 || count > kMaxScheduleEvents) {
        return Result<std::vector<Instant>>::err(ErrorCode::out_of_range, "schedule count out of range");
    }
    if (start.seconds < kMinInstantSeconds || start.seconds > kMaxInstantSeconds) {
        return Result<std::vector<Instant>>::err(ErrorCode::out_of_range, "schedule start out of range");
    }
    const std::int64_t last_index = static_cast<std::int64_t>(count - 1);
    if (last_index > (kMaxInstantSeconds - start.seconds) / every.seconds) {
        return Result<std::vector<Instant>>::err(ErrorCode::out_of_range, "schedule exceeds supported time range");
    }
    std::vector<Instant> result;
    result.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        result.push_back(Instant{start.seconds + static_cast<std::int64_t>(i) * every.seconds});
    }
    return Result<std::vector<Instant>>::ok(std::move(result));
}

}  // namespace hrt
