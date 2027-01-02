#pragma once

#include <cstddef>
#include <span>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"

namespace hrt {

struct FactorSummary {
    Fp estimate_t;
    Fp low_t;
    Fp high_t;
    bool bound_contact;
};

inline Result<FactorSummary> summarize_factor_posterior(
    std::span<const Fp> grid_t,
    std::span<const Fp> weights,
    std::size_t estimate_index,
    Fp t_min,
    Fp t_max,
    Fp bound_tolerance) {
    if (grid_t.empty() || grid_t.size() != weights.size() ||
        estimate_index >= grid_t.size()) {
        return Result<FactorSummary>::err(ErrorCode::invalid_argument,
                                          "invalid posterior grid or weights");
    }
    Fp total = Fp::zero();
    for (const Fp weight : weights) {
        if (weight < Fp::zero()) {
            return Result<FactorSummary>::err(ErrorCode::invalid_argument,
                                              "posterior weight must not be negative");
        }
        total = sat_add(total, weight);
    }
    if (total <= Fp::zero()) {
        return Result<FactorSummary>::err(ErrorCode::invalid_argument,
                                          "posterior weights sum to zero");
    }
    const Fp low_mass = sat_div(total, Fp::from_int(20));
    const Fp high_mass = sat_mul(total, Fp::from_ratio(19, 20));
    Fp cumulative = Fp::zero();
    Fp low = grid_t.front();
    Fp high = grid_t.back();
    bool low_found = false;
    bool high_found = false;
    for (std::size_t i = 0; i < grid_t.size(); ++i) {
        cumulative = sat_add(cumulative, weights[i]);
        if (!low_found && cumulative >= low_mass) {
            low = grid_t[i];
            low_found = true;
        }
        if (!high_found && cumulative >= high_mass) {
            high = grid_t[i];
            high_found = true;
            break;
        }
    }
    const auto near_endpoint = [&](Fp value) {
        return sat_sub(value, t_min) <= bound_tolerance ||
               sat_sub(t_max, value) <= bound_tolerance;
    };
    const Fp estimate = grid_t[estimate_index];
    const bool bound_contact =
        near_endpoint(estimate) || near_endpoint(low) || near_endpoint(high);
    return Result<FactorSummary>::ok(FactorSummary{estimate, low, high, bound_contact});
}

}  // namespace hrt
