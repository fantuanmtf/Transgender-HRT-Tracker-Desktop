#pragma once

#include "hrt/base/fp.h"
#include "hrt/base/fp_exp.h"

namespace hrt {

inline constexpr Fp kObservationSigma = Fp::from_ratio(3, 10);
inline constexpr Fp kResidualClamp = Fp::from_int(100);

inline Fp squared_observation_term(Fp predicted, Fp measured) {
    if (measured <= Fp::zero()) return Fp::max();
    const Fp delta = sat_sub(predicted, measured);
    const Fp denominator = sat_mul(kObservationSigma, measured);
    Fp residual = sat_div(delta, denominator);
    if (residual < Fp::zero()) residual = sat_neg(residual);
    if (residual > kResidualClamp) residual = kResidualClamp;
    return sat_mul(residual, residual);
}

inline Fp prior_term(Fp t, Fp prior_sigma) {
    if (prior_sigma <= Fp::zero()) return Fp::max();
    const Fp ratio = sat_div(t, prior_sigma);
    return sat_mul(ratio, ratio);
}

inline Fp posterior_weight(Fp q, Fp q_min) {
    const Fp delta = sat_sub(q, q_min);
    const Fp half = sat_div(delta, Fp::from_int(2));
    return fp_exp(sat_neg(half));
}

}  // namespace hrt
