#pragma once

#include <cstdint>

#include "hrt/base/fp.h"

namespace hrt {

inline constexpr Fp kLn2 = Fp::from_raw(2977044472LL);  // 0.6931471805599453 * 2^32

inline constexpr int round_to_int(Fp value) noexcept {
    const std::int64_t whole = value.raw / (std::int64_t{1} << 32);
    const std::int64_t remainder = value.raw % (std::int64_t{1} << 32);
    const std::int64_t abs_remainder = remainder < 0 ? -remainder : remainder;
    if (abs_remainder < (std::int64_t{1} << 31)) return static_cast<int>(whole);
    return static_cast<int>(whole + (value.raw < 0 ? -1 : 1));
}

inline Fp fp_exp(Fp x) noexcept {
    if (x.raw == 0) return Fp::one();
    if (x > Fp::from_int(23)) return Fp::max();
    if (x < Fp::from_int(-50)) return Fp::zero();

    const int n = round_to_int(sat_div(x, kLn2));
    const Fp r = sat_sub(x, sat_mul_int(kLn2, n));

    Fp p = Fp::from_ratio(1, 3628800);  // 1/10!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 362880));   // 1/9!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 40320));    // 1/8!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 5040));     // 1/7!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 720));      // 1/6!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 120));      // 1/5!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 24));       // 1/4!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 6));        // 1/3!
    p = sat_add(sat_mul(p, r), Fp::from_ratio(1, 2));        // 1/2!
    p = sat_add(sat_mul(p, r), Fp::one());
    p = sat_add(sat_mul(p, r), Fp::one());

    if (p.raw <= 0) return Fp::zero();
    if (n >= 0) {
        if (n >= 63) return Fp::max();
        const i128 shifted = static_cast<i128>(p.raw) << n;
        return Fp::from_raw(Fp::clamp(shifted));
    }
    const int shift = -n;
    if (shift >= 63) return Fp::zero();
    const i128 rounded = static_cast<i128>(p.raw) + (static_cast<i128>(1) << (shift - 1));
    return Fp::from_raw(Fp::clamp(rounded >> shift));
}

}  // namespace hrt
