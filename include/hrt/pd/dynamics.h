#pragma once

#include <cstdint>

#include "hrt/base/fp.h"
#include "hrt/base/fp_exp.h"

namespace hrt {

struct ShbgRouteConcentrations {
    Fp oral_pg_ml{Fp::zero()};
    Fp parenteral_pg_ml{Fp::zero()};
};

inline Fp hpg_target(Fp effective_e2_pg_ml) {
    if (effective_e2_pg_ml <= Fp::zero()) return Fp::one();
    const Fp sum = sat_add(effective_e2_pg_ml, Fp::from_int(50));
    const Fp fraction = sat_div(effective_e2_pg_ml, sum);
    const Fp inhibition = sat_mul(Fp::from_ratio(95, 100), fraction);
    const Fp target = sat_sub(Fp::one(), inhibition);
    return target < Fp::zero() ? Fp::zero() : target;
}

inline Fp step_hpg(Fp r, Fp effective_e2_pg_ml, std::int64_t dt_seconds) {
    if (dt_seconds <= 0) return r;
    const Fp target = hpg_target(effective_e2_pg_ml);
    const Fp decay = fp_exp(Fp::from_ratio(-dt_seconds, 86400));
    return sat_add(target, sat_mul(sat_sub(r, target), decay));
}

inline Fp shbg_target(ShbgRouteConcentrations concentrations, Fp total_t_pg_ml) {
    if (concentrations.oral_pg_ml < Fp::zero() ||
        concentrations.parenteral_pg_ml < Fp::zero() ||
        total_t_pg_ml < Fp::zero()) {
        return Fp::zero();
    }
    const Fp u_oral = sat_div(concentrations.oral_pg_ml, Fp::from_int(75));
    const Fp u_parenteral = sat_div(concentrations.parenteral_pg_ml, Fp::from_int(500));
    const Fp numerator = sat_add(sat_mul_int(u_oral, 3), sat_mul_int(u_parenteral, 2));
    const Fp denominator = sat_add(Fp::one(), sat_add(u_oral, u_parenteral));
    const Fp rise = sat_div(numerator, denominator);
    const Fp t_drive = sat_div(total_t_pg_ml, Fp::from_int(6000));
    const Fp t_frac = sat_div(t_drive, sat_add(Fp::one(), t_drive));
    const Fp t_factor = sat_sub(Fp::one(), sat_mul(Fp::from_ratio(4, 10), t_frac));
    const Fp e2_factor = sat_add(Fp::one(), rise);
    Fp target = sat_mul(Fp::from_int(40), sat_mul(e2_factor, t_factor));
    if (target < Fp::zero()) target = Fp::zero();
    return target;
}

inline Fp step_shbg(Fp s, Fp target, std::int64_t dt_seconds) {
    if (dt_seconds <= 0) return s;
    const Fp fraction = sat_div(Fp::from_ratio(dt_seconds, 604800), Fp::one());
    const Fp decay = fp_exp(sat_neg(sat_mul(kLn2, fraction)));
    return sat_add(target, sat_mul(sat_sub(s, target), decay));
}

}  // namespace hrt
