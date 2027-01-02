#pragma once

#include <cstdint>
#include <string>

#include "hrt/base/fp.h"

namespace hrt {

inline std::string format_scaled_decimal(std::int64_t scaled, std::uint32_t decimals) {
    __extension__ using u128 = unsigned __int128;
    const bool negative = scaled < 0;
    u128 magnitude = 0;
    if (negative) {
        magnitude = static_cast<u128>(-(scaled + 1)) + 1;
    } else {
        magnitude = static_cast<u128>(scaled);
    }

    u128 divisor = 1;
    for (std::uint32_t i = 0; i < decimals; ++i) divisor *= 10;
    const u128 whole = magnitude / divisor;
    const u128 fraction = magnitude % divisor;

    std::string out;
    if (negative && magnitude != 0) out += '-';
    out += std::to_string(static_cast<std::uint64_t>(whole));
    if (decimals > 0) {
        out += '.';
        std::string digits = std::to_string(static_cast<std::uint64_t>(fraction));
        if (digits.size() < decimals) out.append(decimals - digits.size(), '0');
        out += digits;
    }
    return out;
}

inline std::string format_fp_decimal(Fp value, std::uint32_t decimals) {
    __extension__ using i128 = __int128;
    i128 scale = 1;
    for (std::uint32_t i = 0; i < decimals; ++i) scale *= 10;
    const i128 rounded = Fp::rounded_div(
        static_cast<i128>(value.raw) * scale, static_cast<i128>(1) << 32);
    return format_scaled_decimal(static_cast<std::int64_t>(rounded), decimals);
}

}  // namespace hrt
