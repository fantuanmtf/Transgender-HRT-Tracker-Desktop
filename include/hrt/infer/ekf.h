#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "hrt/infer/checks.h"
#include "hrt/infer/constants.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

namespace ekf_detail {

inline bool log_prediction(const InferenceProblem& problem, double log_k,
                           double time, double& out) {
    const double theta[2] = {0.0, log_k};
    double value = 0.0;
    if (!problem.log_predict(theta, 2, &time, 1, &value)) return false;
    if (!finite_value(value)) return false;
    out = value;
    return true;
}

inline bool log_prediction_and_slope(const InferenceProblem& problem,
                                     double log_k, double time,
                                     double& value, double& slope) {
    if (!log_prediction(problem, log_k, time, value)) return false;
    const double h = 1e-4;
    if (log_k - h >= kLogKMin && log_k + h <= kLogKMax) {
        double plus = 0.0;
        double minus = 0.0;
        if (!log_prediction(problem, log_k + h, time, plus) ||
            !log_prediction(problem, log_k - h, time, minus)) {
            return false;
        }
        slope = (plus - minus) / (2.0 * h);
    } else if (log_k + h <= kLogKMax) {
        double plus = 0.0;
        if (!log_prediction(problem, log_k + h, time, plus)) return false;
        slope = (plus - value) / h;
    } else {
        double minus = 0.0;
        if (!log_prediction(problem, log_k - h, time, minus)) return false;
        slope = (value - minus) / h;
    }
    return finite_value(slope);
}

}  // namespace ekf_detail

inline MethodOutcome evaluate_ekf(const InferenceProblem& problem) {
    const std::size_t n = problem.times.size();
    if (n < 3 || problem.cluster_count < 3) {
        return MethodOutcome::refuse(
            "ekf requires at least 3 usable labs and 3 clusters; found " +
            std::to_string(n) + " labs and " +
            std::to_string(problem.cluster_count) + " clusters");
    }

    double mean[2] = {0.0, 0.0};
    double cov[2][2] = {{kDefaultPriorSdS * kDefaultPriorSdS, 0.0},
                        {0.0, kDefaultPriorSdK * kDefaultPriorSdK}};
    const double q00 = std::log(1.01) * std::log(1.01);
    const double q11 = std::log(1.005) * std::log(1.005);
    const double r = kMeasSigma * kMeasSigma;

    for (std::size_t i = 0; i < n; ++i) {
        double predicted = 0.0;
        double slope = 0.0;
        if (!ekf_detail::log_prediction_and_slope(
                problem, mean[1], problem.times[i], predicted, slope)) {
            return MethodOutcome::refuse(
                "ekf failed to evaluate the prediction field");
        }
        cov[0][0] += q00;
        cov[1][1] += q11;

        const double innovation = problem.log_obs[i] - (mean[0] + predicted);
        const double s = cov[0][0] + 2.0 * slope * cov[0][1] +
                         slope * slope * cov[1][1] + r;
        if (!(s > 0.0) || !finite_value(s)) {
            return MethodOutcome::refuse("ekf innovation variance is not positive");
        }
        const double k0 = (cov[0][0] + cov[0][1] * slope) / s;
        const double k1 = (cov[1][0] + cov[1][1] * slope) / s;
        mean[0] = clamp_value(mean[0] + k0 * innovation, kLogSMin, kLogSMax);
        mean[1] = clamp_value(mean[1] + k1 * innovation, kLogKMin, kLogKMax);

        const double n00 = (1.0 - k0) * cov[0][0] - k0 * slope * cov[1][0];
        const double n01 = (1.0 - k0) * cov[0][1] - k0 * slope * cov[1][1];
        const double n10 = -k1 * cov[0][0] + (1.0 - k1 * slope) * cov[1][0];
        const double n11 = -k1 * cov[0][1] + (1.0 - k1 * slope) * cov[1][1];
        cov[0][0] = n00;
        cov[0][1] = n01;
        cov[1][0] = n10;
        cov[1][1] = n11;
    }

    if (cov[0][0] <= 0.0 || cov[1][1] <= 0.0) {
        return MethodOutcome::refuse("ekf covariance is not positive");
    }
    const double sd_s = std::sqrt(cov[0][0]);
    const double sd_k = std::sqrt(cov[1][1]);
    std::vector<FactorInterval> factors;
    factors.push_back(make_factor_interval(
        "s", mean[0], mean[0] - kZ90 * sd_s, mean[0] + kZ90 * sd_s,
        kLogSMin, kLogSMax, kDefaultPriorSdS, "ln s initial N(0, 0.5^2)"));
    factors.push_back(make_factor_interval(
        "k", mean[1], mean[1] - kZ90 * sd_k, mean[1] + kZ90 * sd_k,
        kLogKMin, kLogKMax, kDefaultPriorSdK, "ln k initial N(0, 0.35^2)"));
    const std::string refusal = width_refusal(factors);
    if (!refusal.empty()) return MethodOutcome::refuse(refusal);

    MethodOutcome outcome;
    outcome.accepted = true;
    outcome.factors = std::move(factors);
    outcome.notes.push_back("filtered, causal state");
    return outcome;
}

}  // namespace hrt::infer
