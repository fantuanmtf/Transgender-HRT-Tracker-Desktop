#pragma once

#include <vector>

#include "hrt/fit/grid.h"
#include "hrt/fit/method.h"
#include "hrt/fit/objective.h"
#include "hrt/fit/posterior.h"

namespace hrt {

inline Result<CalibrationEvaluation> evaluate_exposure_ke(
    const CalibrationMethodSpec& spec,
    const CalibrationInput& input) {
    if (spec.factors.size() < 2) {
        return Result<CalibrationEvaluation>::err(ErrorCode::invalid_argument,
                                                  "exposure-ke method requires two factors");
    }
    for (const CalibrationObservation& observation : input.observations) {
        if (observation.measured <= Fp::zero()) {
            return Result<CalibrationEvaluation>::err(ErrorCode::invalid_argument,
                                                      "measured value must be positive");
        }
    }
    const CalibrationFactorSpec& s_factor = spec.factors[0];
    const CalibrationFactorSpec& k_factor = spec.factors[1];
    const auto s_grid = make_log2_grid(s_factor.t_min, s_factor.t_max, s_factor.grid_points);
    if (!s_grid.ok()) {
        return Result<CalibrationEvaluation>::err(s_grid.error().code, s_grid.error().message);
    }
    const auto k_grid = make_log2_grid(k_factor.t_min, k_factor.t_max, k_factor.grid_points);
    if (!k_grid.ok()) {
        return Result<CalibrationEvaluation>::err(k_grid.error().code, k_grid.error().message);
    }
    const std::size_t ns = s_grid.value().count;
    const std::size_t nk = k_grid.value().count;
    std::vector<Fp> s_ts(ns);
    std::vector<Fp> k_ts(nk);
    std::vector<Fp> s_factors(ns);
    std::vector<Fp> k_factors(nk);
    for (std::size_t i = 0; i < ns; ++i) {
        s_ts[i] = grid_t(s_grid.value(), i);
        s_factors[i] = factor_from_log2(s_ts[i]);
    }
    for (std::size_t j = 0; j < nk; ++j) {
        k_ts[j] = grid_t(k_grid.value(), j);
        k_factors[j] = factor_from_log2(k_ts[j]);
    }
    const std::size_t total = ns * nk;
    std::vector<Fp> qs(total, Fp::zero());
    std::vector<bool> valid(total, false);
    bool has_valid = false;
    Fp q_min = Fp::zero();
    std::size_t best_s = 0;
    std::size_t best_k = 0;
    for (std::size_t i = 0; i < ns; ++i) {
        for (std::size_t j = 0; j < nk; ++j) {
            const std::size_t index = i * nk + j;
            Fp q = sat_add(prior_term(s_ts[i], s_factor.prior_sigma),
                           prior_term(k_ts[j], k_factor.prior_sigma));
            bool candidate_valid = true;
            for (const CalibrationObservation& observation : input.observations) {
                const auto predicted = predict_analyte_level(
                    input.doses, input.analyte, observation.at, s_factors[i], k_factors[j]);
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
            valid[index] = true;
            qs[index] = q;
            if (!has_valid || q < q_min) {
                has_valid = true;
                q_min = q;
                best_s = i;
                best_k = j;
            }
        }
    }
    if (!has_valid) {
        return Result<CalibrationEvaluation>::ok(CalibrationEvaluation{false, {}});
    }
    std::vector<Fp> weights(total, Fp::zero());
    std::vector<Fp> s_weights(ns, Fp::zero());
    std::vector<Fp> k_weights(nk, Fp::zero());
    for (std::size_t i = 0; i < ns; ++i) {
        for (std::size_t j = 0; j < nk; ++j) {
            const std::size_t index = i * nk + j;
            if (!valid[index]) continue;
            const Fp weight = posterior_weight(qs[index], q_min);
            weights[index] = weight;
            s_weights[i] = sat_add(s_weights[i], weight);
            k_weights[j] = sat_add(k_weights[j], weight);
        }
    }
    const auto s_summary = summarize_factor_posterior(
        s_ts, s_weights, best_s, s_factor.t_min, s_factor.t_max, s_grid.value().t_step);
    if (!s_summary.ok()) {
        return Result<CalibrationEvaluation>::err(s_summary.error().code, s_summary.error().message);
    }
    const auto k_summary = summarize_factor_posterior(
        k_ts, k_weights, best_k, k_factor.t_min, k_factor.t_max, k_grid.value().t_step);
    if (!k_summary.ok()) {
        return Result<CalibrationEvaluation>::err(k_summary.error().code, k_summary.error().message);
    }
    CalibrationEvaluation evaluation;
    evaluation.has_valid_grid = true;
    evaluation.factors.push_back(CalibrationFactorEstimate{
        s_summary.value().estimate_t, s_summary.value().low_t, s_summary.value().high_t,
        s_summary.value().bound_contact});
    evaluation.factors.push_back(CalibrationFactorEstimate{
        k_summary.value().estimate_t, k_summary.value().low_t, k_summary.value().high_t,
        k_summary.value().bound_contact});
    return Result<CalibrationEvaluation>::ok(std::move(evaluation));
}

}  // namespace hrt
