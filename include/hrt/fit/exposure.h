#pragma once

#include <vector>

#include "hrt/fit/grid.h"
#include "hrt/fit/method.h"
#include "hrt/fit/objective.h"
#include "hrt/fit/posterior.h"

namespace hrt {

inline Result<CalibrationEvaluation> evaluate_exposure(
    const CalibrationMethodSpec& spec,
    const CalibrationInput& input) {
    if (spec.factors.empty()) {
        return Result<CalibrationEvaluation>::err(ErrorCode::invalid_argument,
                                                  "exposure method requires a factor");
    }
    for (const CalibrationObservation& observation : input.observations) {
        if (observation.measured <= Fp::zero()) {
            return Result<CalibrationEvaluation>::err(ErrorCode::invalid_argument,
                                                      "measured value must be positive");
        }
    }
    const CalibrationFactorSpec& factor = spec.factors[0];
    const auto grid = make_log2_grid(factor.t_min, factor.t_max, factor.grid_points);
    if (!grid.ok()) {
        return Result<CalibrationEvaluation>::err(grid.error().code, grid.error().message);
    }
    std::vector<Fp> grid_ts(grid.value().count);
    std::vector<Fp> qs(grid.value().count, Fp::zero());
    std::vector<bool> valid(grid.value().count, false);
    bool has_valid = false;
    Fp q_min = Fp::zero();
    std::size_t best_index = 0;
    for (std::size_t i = 0; i < grid.value().count; ++i) {
        const Fp t = grid_t(grid.value(), i);
        grid_ts[i] = t;
        const Fp s = factor_from_log2(t);
        Fp q = prior_term(t, factor.prior_sigma);
        bool candidate_valid = true;
        for (const CalibrationObservation& observation : input.observations) {
            const auto predicted = predict_analyte_level(
                input.doses, input.analyte, observation.at, s, Fp::one());
            if (!predicted.ok()) {
                return Result<CalibrationEvaluation>::err(predicted.error().code,
                                                          predicted.error().message);
            }
            if (predicted.value().saturated || predicted.value().level <= Fp::zero()) {
                candidate_valid = false;
                break;
            }
            q = sat_add(q, squared_observation_term(predicted.value().level,
                                                    observation.measured));
        }
        if (!candidate_valid) continue;
        valid[i] = true;
        qs[i] = q;
        if (!has_valid || q < q_min) {
            has_valid = true;
            q_min = q;
            best_index = i;
        }
    }
    if (!has_valid) {
        return Result<CalibrationEvaluation>::ok(CalibrationEvaluation{false, {}});
    }
    std::vector<Fp> weights(grid.value().count, Fp::zero());
    for (std::size_t i = 0; i < grid.value().count; ++i) {
        if (valid[i]) weights[i] = posterior_weight(qs[i], q_min);
    }
    const auto summary = summarize_factor_posterior(
        grid_ts, weights, best_index, factor.t_min, factor.t_max, grid.value().t_step);
    if (!summary.ok()) {
        return Result<CalibrationEvaluation>::err(summary.error().code, summary.error().message);
    }
    CalibrationEvaluation evaluation;
    evaluation.has_valid_grid = true;
    evaluation.factors.push_back(CalibrationFactorEstimate{
        summary.value().estimate_t, summary.value().low_t, summary.value().high_t,
        summary.value().bound_contact});
    return Result<CalibrationEvaluation>::ok(std::move(evaluation));
}

}  // namespace hrt
