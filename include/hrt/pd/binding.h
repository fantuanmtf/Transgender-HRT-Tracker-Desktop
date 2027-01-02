#pragma once

#include <cstdint>

#include "hrt/base/decimal.h"
#include "hrt/base/fp.h"
#include "hrt/base/result.h"

namespace hrt {

struct FreeBioHormone {
    Fp free_pg_ml{Fp::zero()};
    Fp bioavailable_pg_ml{Fp::zero()};
};

namespace pd_binding_detail {

inline u128 integer_sqrt(u128 value) {
    if (value == 0) return 0;
    u128 result = 0;
    u128 bit = static_cast<u128>(1) << 126;
    while (bit > value) bit >>= 2;
    while (bit != 0) {
        if (value >= result + bit) {
            value -= result + bit;
            result = (result >> 1) + bit;
        } else {
            result >>= 1;
        }
        bit >>= 2;
    }
    return result;
}

inline Fp bound_toward_zero(Fp value, Fp lower, Fp upper) {
    if (value < lower) return lower;
    if (value > upper) return upper;
    return value;
}

}  // namespace pd_binding_detail

inline Fp fp_sqrt(Fp value) {
    if (value.raw <= 0) return Fp::zero();
    const u128 scaled = static_cast<u128>(static_cast<std::uint64_t>(value.raw)) << 32;
    const u128 root = pd_binding_detail::integer_sqrt(scaled);
    if (root > static_cast<u128>(Fp::max().raw)) return Fp::max();
    return Fp::from_raw(static_cast<std::int64_t>(root));
}

// SoderGard mass action for estradiol. Inputs are total E2 pg/mL,
// SHBG nmol/L, and albumin g/L. Constants from docs/pk/pkpd.md.
inline Result<FreeBioHormone> free_bioavailable_e2(Fp total_pg_ml,
                                                   Fp shbg_nmol_l,
                                                   Fp albumin_g_l) {
    if (total_pg_ml < Fp::zero() || shbg_nmol_l < Fp::zero() ||
        albumin_g_l < Fp::zero()) {
        return Result<FreeBioHormone>::err(ErrorCode::invalid_argument,
                                           "binding inputs must not be negative");
    }
    if (total_pg_ml == Fp::zero()) {
        return Result<FreeBioHormone>::ok(FreeBioHormone{});
    }
    const Fp a_shbg = Fp::from_ratio(314, 272380);
    const Fp shbg_coeff = Fp::from_ratio(314, 1000);
    const Fp a_alb = Fp::from_ratio(42100, 272380000000LL);
    const Fp alb_coeff = Fp::from_ratio(421, 665);
    const auto total_of_free = [&](Fp free_pg_ml) {
        const Fp denom_s = sat_add(Fp::one(), sat_mul(a_shbg, free_pg_ml));
        const Fp site_term = sat_div(
            sat_mul(sat_mul(shbg_nmol_l, shbg_coeff), free_pg_ml), denom_s);
        const Fp denom_a = sat_add(Fp::one(), sat_mul(a_alb, free_pg_ml));
        const Fp alb_term = sat_div(
            sat_mul(sat_mul(albumin_g_l, alb_coeff), free_pg_ml), denom_a);
        return sat_add(free_pg_ml, sat_add(site_term, alb_term));
    };
    Fp low = Fp::zero();
    Fp high = total_pg_ml;
    for (int i = 0; i < 80; ++i) {
        const Fp mid = sat_add(low, sat_mul(sat_sub(high, low), Fp::from_ratio(1, 2)));
        const Fp value = total_of_free(mid);
        if (value.raw == Fp::max().raw || value > total_pg_ml) {
            high = mid;
        } else {
            low = mid;
        }
        if (high.raw - low.raw <= 1) break;
    }
    const Fp free = sat_mul(sat_add(low, high), Fp::from_ratio(1, 2));
    const Fp bio_factor = sat_add(Fp::one(), sat_mul(alb_coeff, albumin_g_l));
    return Result<FreeBioHormone>::ok(
        FreeBioHormone{free, sat_mul(free, bio_factor)});
}

// Vermeulen quadratic for testosterone. Inputs are total T pg/mL,
// SHBG nmol/L, and albumin g/dL (canonical lab unit).
inline Result<FreeBioHormone> free_bioavailable_t(Fp total_pg_ml,
                                                  Fp shbg_nmol_l,
                                                  Fp albumin_g_dl) {
    if (total_pg_ml < Fp::zero() || shbg_nmol_l < Fp::zero() ||
        albumin_g_dl < Fp::zero()) {
        return Result<FreeBioHormone>::err(ErrorCode::invalid_argument,
                                           "binding inputs must not be negative");
    }
    if (total_pg_ml == Fp::zero()) {
        return Result<FreeBioHormone>::ok(FreeBioHormone{});
    }
    const Fp total_nmol = sat_div(total_pg_ml, Fp::from_ratio(2884, 10));
    const Fp albumin_sites = sat_mul(
        albumin_g_dl, Fp::from_ratio(10000000000LL, 66500));
    const Fp alb_factor = sat_mul(albumin_sites, Fp::from_ratio(36, 1000000));
    const Fp a = sat_add(Fp::one(), alb_factor);
    const Fp b = sat_sub(sat_add(sat_add(Fp::one(), shbg_nmol_l), alb_factor), total_nmol);
    Fp disc = sat_add(sat_mul(b, b),
                      sat_mul(sat_mul_int(a, 4), total_nmol));
    if (disc < Fp::zero()) disc = Fp::zero();
    const Fp root = fp_sqrt(disc);
    const Fp numerator = sat_sub(root, b);
    Fp free_nmol = Fp::zero();
    if (numerator > Fp::zero()) {
        free_nmol = sat_div(numerator, sat_mul_int(a, 2));
    }
    const Fp bio_nmol = sat_mul(free_nmol, sat_add(Fp::one(), alb_factor));
    const Fp to_pg_ml = Fp::from_ratio(2884, 10);
    return Result<FreeBioHormone>::ok(FreeBioHormone{
        sat_mul(free_nmol, to_pg_ml), sat_mul(bio_nmol, to_pg_ml)});
}

}  // namespace hrt
