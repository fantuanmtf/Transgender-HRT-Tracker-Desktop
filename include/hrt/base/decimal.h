#pragma once

#include <cstdint>
#include <string_view>

#include "hrt/base/result.h"

namespace hrt {

__extension__ using u128 = unsigned __int128;

// Parses a non-negative decimal string into value * 10^decimals without floating point.
// More fractional digits are allowed only when the extra digits are zero.
// Values above max_scaled are out_of_range.
inline Result<std::uint64_t> parse_scaled_decimal(
    std::string_view text, std::uint32_t decimals, std::uint64_t max_scaled) {
    if (text.empty()) return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "empty decimal");

    const std::size_t dot = text.find('.');
    if (dot != std::string_view::npos && text.find('.', dot + 1) != std::string_view::npos) {
        return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "multiple decimal points");
    }
    const std::string_view whole = dot == std::string_view::npos ? text : text.substr(0, dot);
    const std::string_view fraction = dot == std::string_view::npos ? std::string_view{} : text.substr(dot + 1);
    if (whole.empty()) return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "missing integer digits");
    if (dot != std::string_view::npos && fraction.empty()) {
        return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "missing fractional digits");
    }
    for (char ch : whole) {
        if (ch < '0' || ch > '9') return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "invalid digit");
    }
    for (char ch : fraction) {
        if (ch < '0' || ch > '9') return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "invalid digit");
    }

    const u128 max_value = static_cast<u128>(max_scaled);
    u128 scaled = 0;
    for (char ch : whole) {
        scaled = scaled * 10 + static_cast<unsigned>(ch - '0');
        if (scaled > max_value) return Result<std::uint64_t>::err(ErrorCode::out_of_range, "decimal above maximum");
    }

    std::uint32_t consumed = 0;
    for (std::size_t i = 0; i < fraction.size(); ++i) {
        const unsigned digit = static_cast<unsigned>(fraction[i] - '0');
        if (consumed < decimals) {
            scaled = scaled * 10 + digit;
            ++consumed;
            if (scaled > max_value) return Result<std::uint64_t>::err(ErrorCode::out_of_range, "decimal above maximum");
        } else if (digit != 0) {
            return Result<std::uint64_t>::err(ErrorCode::invalid_argument, "excess non-zero fraction digit");
        }
    }
    while (consumed < decimals) {
        scaled *= 10;
        ++consumed;
        if (scaled > max_value) return Result<std::uint64_t>::err(ErrorCode::out_of_range, "decimal above maximum");
    }
    return Result<std::uint64_t>::ok(static_cast<std::uint64_t>(scaled));
}

}  // namespace hrt
