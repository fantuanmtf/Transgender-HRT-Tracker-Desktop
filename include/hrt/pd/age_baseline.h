#pragma once

#include <array>
#include <cstdint>

#include "hrt/base/fp.h"

namespace hrt {

struct AgeTestosteroneBaseline {
    Fp testosterone_pg_ml{Fp::zero()};
    bool age_extrapolated{false};
};

// Khairullah 2014 PMID 25268961 Table 2 pooled weighted mean total T by
// age-band midpoint; pg/mL = nmol/L * 28.84 * 10. Exact rational constants.
inline constexpr std::array<Fp, 7> kAgeTestosteroneMidpointPgMl{
    Fp::from_ratio(213416, 1000),   // 6.5 y: 0.74 nmol/L
    Fp::from_ratio(196112, 1000),   // 8.5 y: 0.68 nmol/L
    Fp::from_ratio(617176, 1000),   // 10.5 y: 2.14 nmol/L
    Fp::from_ratio(2315852, 1000),  // 12.5 y: 8.03 nmol/L
    Fp::from_ratio(3881864, 1000),  // 14.5 y: 13.46 nmol/L
    Fp::from_ratio(4882612, 1000),  // 16.5 y: 16.93 nmol/L
    Fp::from_ratio(4816280, 1000),  // 18.5 y: 16.70 nmol/L
};

// Twice the age-band midpoints, so integer profile ages interpolate exactly.
inline constexpr std::array<std::int32_t, 7> kAgeTestosteroneMidpointYears2{
    13, 17, 21, 25, 29, 33, 37};

inline constexpr Fp kGonadectomyTestosteroneFloorPgMl = Fp::from_int(200);

inline AgeTestosteroneBaseline age_testosterone_baseline(std::uint16_t age_years) {
    const std::int32_t age2 = static_cast<std::int32_t>(age_years) * 2;
    AgeTestosteroneBaseline result;
    if (age2 <= kAgeTestosteroneMidpointYears2.front()) {
        result.testosterone_pg_ml = kAgeTestosteroneMidpointPgMl.front();
        result.age_extrapolated = age2 < kAgeTestosteroneMidpointYears2.front();
        return result;
    }
    if (age2 >= kAgeTestosteroneMidpointYears2.back()) {
        result.testosterone_pg_ml = kAgeTestosteroneMidpointPgMl.back();
        result.age_extrapolated = age2 > kAgeTestosteroneMidpointYears2.back();
        return result;
    }
    for (std::size_t i = 0; i + 1 < kAgeTestosteroneMidpointPgMl.size(); ++i) {
        const std::int32_t lo = kAgeTestosteroneMidpointYears2[i];
        const std::int32_t hi = kAgeTestosteroneMidpointYears2[i + 1];
        if (age2 < hi) {
            const Fp fraction = Fp::from_ratio(age2 - lo, hi - lo);
            const Fp diff = sat_sub(kAgeTestosteroneMidpointPgMl[i + 1],
                                    kAgeTestosteroneMidpointPgMl[i]);
            result.testosterone_pg_ml =
                sat_add(kAgeTestosteroneMidpointPgMl[i], sat_mul(diff, fraction));
            result.age_extrapolated = false;
            return result;
        }
    }
    result.testosterone_pg_ml = kAgeTestosteroneMidpointPgMl.back();
    return result;
}

}  // namespace hrt
