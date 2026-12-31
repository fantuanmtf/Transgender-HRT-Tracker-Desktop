#pragma once

#include <cstdint>
#include <limits>

#include "hrt/base/fp_exp.h"
#include "hrt/pk/params.h"

namespace hrt {

namespace detail {

// Computes (F * dose_ug * 1000 / V) * factor in pg/mL as Q32.32. The
// factor is applied before the final saturation so a large base cannot
// saturate early and then lose accuracy when the factor is small.
inline Fp bateman_scaled(const BatemanParams& params, std::int64_t dose_ug,
                         Fp factor) noexcept {
    if (factor.raw <= 0) return Fp::zero();
    const i128 numerator =
        static_cast<i128>(params.bioavailability.raw) * dose_ug * 1000;
    const i128 divisor = params.volume_l.raw;  // validated positive
    const i128 limit = static_cast<i128>(std::numeric_limits<Fp::Raw>::max()) * divisor;
    if (numerator > limit / factor.raw) return Fp::max();
    const i128 product = numerator * factor.raw;
    const i128 raw = Fp::rounded_div(product, divisor);
    if (raw > std::numeric_limits<Fp::Raw>::max()) return Fp::max();
    return Fp::from_raw(static_cast<Fp::Raw>(raw));
}

}  // namespace detail

inline Result<Fp> bateman_level(const BatemanParams& params, std::int64_t dose_ug,
                                std::int64_t elapsed_seconds) {
    const auto valid = validate_bateman_params(params);
    if (!valid.ok()) return Result<Fp>::err(valid.error().code, valid.error().message);
    if (dose_ug < 0) {
        return Result<Fp>::err(ErrorCode::invalid_argument, "dose must be non-negative");
    }
    if (dose_ug == 0 || elapsed_seconds <= params.lag_seconds) {
        return Result<Fp>::ok(Fp::zero());
    }

    const std::int64_t dt = elapsed_seconds - params.lag_seconds;
    const Fp a = fp_exp(sat_neg(sat_mul_int(params.ke_per_second, dt)));

    Fp factor = Fp::zero();
    if (params.ka_per_second == params.ke_per_second) {
        factor = sat_mul(sat_mul_int(params.ka_per_second, dt), a);
    } else {
        const Fp b = fp_exp(sat_neg(sat_mul_int(params.ka_per_second, dt)));
        const Fp difference = sat_sub(a, b);
        const Fp ratio = sat_div(params.ka_per_second,
                                 sat_sub(params.ka_per_second, params.ke_per_second));
        factor = sat_mul(ratio, difference);
    }

    return Result<Fp>::ok(detail::bateman_scaled(params, dose_ug, factor));
}

}  // namespace hrt
