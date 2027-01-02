#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "hrt/infer/checks.h"
#include "hrt/infer/constants.h"
#include "hrt/infer/field.h"
#include "hrt/infer/matrix.h"
#include "hrt/infer/optimize.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

inline MethodOutcome evaluate_hybrid_mipd(const InferenceProblem& problem) {
    const std::size_t n = problem.times.size();
    if (n < 3 || problem.cluster_count < 3) {
        return MethodOutcome::refuse(
            "hybrid-mipd requires at least 3 usable labs and 3 clusters; found " +
            std::to_string(n) + " labs and " +
            std::to_string(problem.cluster_count) + " clusters");
    }

    ClearanceField field(
        [&problem](double k, double time) {
            const double theta[2] = {0.0, std::log(k)};
            double out = 0.0;
            if (!problem.log_predict(theta, 2, &time, 1, &out)) {
                return -std::numeric_limits<double>::infinity();
            }
            return finite_value(out) ? out : -INFINITY;
        },
        problem.times);

    auto objective = [&problem, &field](const Vector& theta) -> double {
        const double a = theta[0];
        const double log_k = theta[1];
        double value = 0.5 * (a / kDefaultPriorSdS) * (a / kDefaultPriorSdS) +
                       0.5 * (log_k / kDefaultPriorSdK) * (log_k / kDefaultPriorSdK);
        for (std::size_t i = 0; i < problem.times.size(); ++i) {
            const double g = field.interpolate(log_k, i);
            if (!finite_value(g)) return std::numeric_limits<double>::infinity();
            const double residual = (problem.log_obs[i] - (a + g)) / kMeasSigma;
            // Student-t with nu=4 is used for every fit (no Gaussian branch).
            value += 0.5 * (kStudentNu + 1.0) *
                     std::log(1.0 + residual * residual / kStudentNu);
        }
        return finite_value(value) ? value : INFINITY;
    };

    const Vector lows = {kLogSMin, kLogKMin};
    const Vector highs = {kLogSMax, kLogKMax};
    const std::size_t starts[5] = {0, 5, 10, 15, 20};
    OptimizationResult best;
    for (std::size_t knot : starts) {
        const double start_k = clearance_log_knot(knot);
        double sum = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double g = field.interpolate(start_k, i);
            if (!finite_value(g)) continue;
            sum += problem.log_obs[i] - g;
        }
        const double start_s = clamp_value(sum / static_cast<double>(n),
                                           kLogSMin, kLogSMax);
        Vector x0 = {clamp_value(start_s, kLogSMin, kLogSMax),
                     clamp_value(start_k, kLogKMin, kLogKMax)};
        const OptimizationResult candidate =
            minimize_bfgs(objective, x0, lows, highs, 50, 1e-7);
        if (!candidate.ok || !finite_value(candidate.value)) continue;
        if (!best.ok || candidate.value < best.value) best = candidate;
    }
    if (!best.ok || !finite_value(best.value)) {
        return MethodOutcome::refuse(
            "hybrid-mipd found no finite MAP over the bounded parameter grid");
    }

    const Matrix hessian =
        numeric_hessian(objective, best.x, lows, highs, 1e-4);
    Matrix covariance;
    if (!invert_matrix(hessian, covariance)) {
        return MethodOutcome::refuse("hybrid-mipd Hessian is not invertible");
    }
    if (covariance[0][0] <= 0.0 || covariance[1][1] <= 0.0 ||
        !finite_value(covariance[0][0]) || !finite_value(covariance[1][1])) {
        return MethodOutcome::refuse("hybrid-mipd covariance is not positive");
    }
    const double sd_s = std::sqrt(covariance[0][0]);
    const double sd_k = std::sqrt(covariance[1][1]);
    std::vector<FactorInterval> factors;
    factors.push_back(make_factor_interval(
        "s", best.x[0], best.x[0] - kZ90 * sd_s, best.x[0] + kZ90 * sd_s,
        kLogSMin, kLogSMax, kDefaultPriorSdS, "ln s ~ N(0, 0.5^2)"));
    factors.push_back(make_factor_interval(
        "k", best.x[1], best.x[1] - kZ90 * sd_k, best.x[1] + kZ90 * sd_k,
        kLogKMin, kLogKMax, kDefaultPriorSdK, "ln k ~ N(0, 0.35^2)"));

    const std::string refusal = width_refusal(factors);
    if (!refusal.empty()) return MethodOutcome::refuse(refusal);

    MethodOutcome outcome;
    outcome.accepted = true;
    outcome.factors = std::move(factors);
    outcome.notes.push_back(
        "Student-t likelihood (nu=4); Laplace covariance intervals.");
    return outcome;
}

}  // namespace hrt::infer
