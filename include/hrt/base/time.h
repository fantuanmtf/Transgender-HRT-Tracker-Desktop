#pragma once

#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>

#include "hrt/base/result.h"

namespace hrt {

struct Instant {
    std::int64_t seconds{};
};

struct Duration {
    std::int64_t seconds{};
};

constexpr bool operator==(Instant a, Instant b) noexcept { return a.seconds == b.seconds; }
constexpr bool operator==(Duration a, Duration b) noexcept { return a.seconds == b.seconds; }

constexpr Instant operator+(Instant instant, std::int64_t seconds) noexcept {
    __extension__ using i128 = __int128;
    const i128 sum = static_cast<i128>(instant.seconds) + seconds;
    const i128 lo = std::numeric_limits<std::int64_t>::min();
    const i128 hi = std::numeric_limits<std::int64_t>::max();
    if (sum < lo) return Instant{static_cast<std::int64_t>(lo)};
    if (sum > hi) return Instant{static_cast<std::int64_t>(hi)};
    return Instant{static_cast<std::int64_t>(sum)};
}

constexpr Instant operator+(Instant instant, Duration duration) noexcept {
    return instant + duration.seconds;
}

inline constexpr std::int64_t kMinInstantSeconds = 0;            // 1970-01-01T00:00:00Z
inline constexpr std::int64_t kMaxInstantSeconds = 253402300799; // 9999-12-31T23:59:59Z

inline constexpr bool is_leap_year(std::int64_t year) noexcept {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

inline constexpr int kDaysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

inline constexpr int days_in_month(std::int64_t year, int month) noexcept {
    if (month < 1 || month > 12) return 0;
    if (month == 2 && is_leap_year(year)) return 29;
    return kDaysInMonth[month - 1];
}

inline constexpr std::int64_t days_from_civil(std::int64_t year, int month, int day) noexcept {
    year -= month <= 2 ? 1 : 0;
    const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
    const std::int64_t yoe = year - era * 400;
    const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const std::int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

inline constexpr void civil_from_days(std::int64_t days, std::int64_t& year, int& month, int& day) noexcept {
    const std::int64_t z = days + 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const std::int64_t doe = z - era * 146097;
    const std::int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    year = yoe + era * 400;
    const int doy = static_cast<int>(doe - (365 * yoe + yoe / 4 - yoe / 100));
    const int mp = (5 * doy + 2) / 153;
    day = doy - (153 * mp + 2) / 5 + 1;
    month = mp + (mp < 10 ? 3 : -9);
    year += month <= 2 ? 1 : 0;
}

inline Result<std::int64_t> parse_digits(std::string_view text) {
    if (text.empty()) return Result<std::int64_t>::err(ErrorCode::invalid_argument, "missing digits");
    std::int64_t value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') {
            return Result<std::int64_t>::err(ErrorCode::invalid_argument, "invalid digit");
        }
        const int digit = ch - '0';
        if (value > (std::numeric_limits<std::int64_t>::max() - digit) / 10) {
            return Result<std::int64_t>::err(ErrorCode::out_of_range, "number too large");
        }
        value = value * 10 + digit;
    }
    return Result<std::int64_t>::ok(value);
}

inline Result<Instant> parse_instant(std::string_view text) {
    if (text.size() != 20 && text.size() != 25) {
        return Result<Instant>::err(ErrorCode::invalid_argument, "invalid instant length");
    }
    if (text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' || text[16] != ':') {
        return Result<Instant>::err(ErrorCode::invalid_argument, "invalid instant separators");
    }
    const auto year = parse_digits(text.substr(0, 4));
    const auto month = parse_digits(text.substr(5, 2));
    const auto day = parse_digits(text.substr(8, 2));
    const auto hour = parse_digits(text.substr(11, 2));
    const auto minute = parse_digits(text.substr(14, 2));
    const auto second = parse_digits(text.substr(17, 2));
    if (!year.ok() || !month.ok() || !day.ok() || !hour.ok() || !minute.ok() || !second.ok()) {
        return Result<Instant>::err(ErrorCode::invalid_argument, "invalid instant digits");
    }
    if (month.value() < 1 || month.value() > 12) {
        return Result<Instant>::err(ErrorCode::invalid_argument, "invalid month");
    }
    if (day.value() < 1 || day.value() > days_in_month(year.value(), static_cast<int>(month.value()))) {
        return Result<Instant>::err(ErrorCode::invalid_argument, "invalid day");
    }
    if (hour.value() > 23 || minute.value() > 59 || second.value() > 59) {
        return Result<Instant>::err(ErrorCode::invalid_argument, "invalid time");
    }

    std::int64_t offset_seconds = 0;
    if (text.size() == 20) {
        if (text[19] != 'Z') return Result<Instant>::err(ErrorCode::invalid_argument, "missing UTC offset");
    } else {
        const char sign = text[19];
        if (sign != '+' && sign != '-') {
            return Result<Instant>::err(ErrorCode::invalid_argument, "invalid UTC offset sign");
        }
        if (text[22] != ':') return Result<Instant>::err(ErrorCode::invalid_argument, "invalid UTC offset");
        const auto offset_hour = parse_digits(text.substr(20, 2));
        const auto offset_minute = parse_digits(text.substr(23, 2));
        if (!offset_hour.ok() || !offset_minute.ok() || offset_minute.value() > 59) {
            return Result<Instant>::err(ErrorCode::invalid_argument, "invalid UTC offset");
        }
        if (offset_hour.value() > 14 || (offset_hour.value() == 14 && offset_minute.value() != 0)) {
            return Result<Instant>::err(ErrorCode::invalid_argument, "UTC offset out of range");
        }
        offset_seconds = offset_hour.value() * 3600 + offset_minute.value() * 60;
        if (sign == '-') offset_seconds = -offset_seconds;
    }

    const std::int64_t local_seconds =
        days_from_civil(year.value(), static_cast<int>(month.value()), static_cast<int>(day.value())) * 86400 +
        hour.value() * 3600 + minute.value() * 60 + second.value();
    const std::int64_t utc_seconds = local_seconds - offset_seconds;
    if (utc_seconds < kMinInstantSeconds || utc_seconds > kMaxInstantSeconds) {
        return Result<Instant>::err(ErrorCode::out_of_range, "instant out of supported range");
    }
    return Result<Instant>::ok(Instant{utc_seconds});
}

inline std::string format_instant(Instant instant) {
    if (instant.seconds < kMinInstantSeconds || instant.seconds > kMaxInstantSeconds) return {};
    const std::int64_t days = instant.seconds / 86400;
    const std::int64_t rem = instant.seconds % 86400;
    std::int64_t year = 0;
    int month = 0;
    int day = 0;
    civil_from_days(days, year, month, day);
    const int hour = static_cast<int>(rem / 3600);
    const int minute = static_cast<int>((rem % 3600) / 60);
    const int second = static_cast<int>(rem % 60);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04lld-%02d-%02dT%02d:%02d:%02dZ",
                  static_cast<long long>(year), month, day, hour, minute, second);
    return buffer;
}

inline Result<Duration> parse_duration(std::string_view text) {
    if (text.size() < 2) return Result<Duration>::err(ErrorCode::invalid_argument, "invalid duration");
    const char unit = text.back();
    std::int64_t multiplier = 0;
    switch (unit) {
        case 's': multiplier = 1; break;
        case 'm': multiplier = 60; break;
        case 'h': multiplier = 3600; break;
        case 'd': multiplier = 86400; break;
        case 'w': multiplier = 604800; break;
        default: return Result<Duration>::err(ErrorCode::invalid_argument, "unknown duration unit");
    }
    const auto digits = parse_digits(text.substr(0, text.size() - 1));
    if (!digits.ok()) return Result<Duration>::err(digits.error().code, digits.error().message);
    if (digits.value() <= 0) return Result<Duration>::err(ErrorCode::invalid_argument, "duration must be positive");
    if (digits.value() > std::numeric_limits<std::int64_t>::max() / multiplier) {
        return Result<Duration>::err(ErrorCode::out_of_range, "duration too large");
    }
    return Result<Duration>::ok(Duration{digits.value() * multiplier});
}

}  // namespace hrt
