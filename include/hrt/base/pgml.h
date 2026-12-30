#pragma once

#include <cstdint>
#include <string>

#include "hrt/base/fp.h"

namespace hrt {

inline constexpr std::int64_t kPgMlSaturatedHundredths = 214748364800LL;  // 2147483648.00

struct PgMl {
    std::int64_t hundredths{};
    bool capped{false};

    static constexpr PgMl zero() noexcept { return PgMl{0, false}; }
    static constexpr PgMl saturated() noexcept {
        return PgMl{kPgMlSaturatedHundredths, true};
    }

    constexpr bool operator==(const PgMl&) const noexcept = default;
};

// Saturating conversion; force_capped ORs the cap flag; negative input becomes 0 with capped=true.
inline PgMl pgml_from_fp(Fp pg_per_ml, bool force_capped) noexcept {
    if (pg_per_ml.raw < 0) return PgMl{0, true};
    const i128 scaled =
        (static_cast<i128>(pg_per_ml.raw) * 100 + (static_cast<i128>(1) << 31)) >> 32;
    bool capped = force_capped;
    std::int64_t hundredths = 0;
    if (scaled >= static_cast<i128>(kPgMlSaturatedHundredths)) {
        hundredths = kPgMlSaturatedHundredths;
        capped = true;
    } else {
        hundredths = static_cast<std::int64_t>(scaled);
    }
    return PgMl{hundredths, capped};
}

inline std::string format_pg_ml(PgMl value) {
    const std::int64_t whole = value.hundredths / 100;
    const std::int64_t fraction = value.hundredths % 100;
    std::string out = std::to_string(whole);
    out += '.';
    if (fraction < 10) out += '0';
    out += std::to_string(fraction);
    out += " pg/mL";
    if (value.capped) out += " [capped]";
    return out;
}

}  // namespace hrt
