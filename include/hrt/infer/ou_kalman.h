#pragma once

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "hrt/infer/constants.h"
#include "hrt/infer/matrix.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

inline MethodOutcome evaluate_ou_kalman(const InferenceProblem& problem) {
    const std::size_t n = problem.times.size();
    if (n < 2) {
        return MethodOutcome::refuse(
            "ou-kalman requires at least 2 usable labs; found " +
            std::to_string(n) + " labs");
    }

    std::vector<double> baseline_log(n, 0.0);
    const double theta[2] = {0.0, 0.0};
    if (!problem.log_predict(theta, 2, problem.times.data(), n,
                             baseline_log.data())) {
        return MethodOutcome::refuse(
            "ou-kalman baseline prediction failed");
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (!finite_value(baseline_log[i])) {
            return MethodOutcome::refuse(
                "ou-kalman baseline prediction failed");
        }
    }

    std::vector<double> residual(n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        residual[i] = problem.log_obs[i] - baseline_log[i];
    }

    const double tau = kOuTauSeconds;
    const double stat_var = kOuStationarySd * kOuStationarySd;
    const double meas_var = kMeasSigma * kMeasSigma;
    Matrix covariance(n, std::vector<double>(n, 0.0));
    Matrix a_matrix(n, std::vector<double>(n, 0.0));
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) {
            covariance[i][j] = stat_var *
                std::exp(-std::fabs(problem.times[i] - problem.times[j]) / tau);
            a_matrix[i][j] = covariance[i][j];
        }
        a_matrix[i][i] += meas_var;
    }
    Matrix inverse_a;
    if (!invert_matrix(a_matrix, inverse_a)) {
        return MethodOutcome::refuse("ou-kalman covariance matrix is singular");
    }
    const Vector alpha = mat_vec(inverse_a, residual);

    const std::vector<double> times = problem.times;
    const Vector alpha_copy = alpha;
    const Matrix inverse_copy = inverse_a;
    auto mean_at = [times, alpha_copy, n, stat_var, tau](double time) {
        std::vector<double> c(n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            c[i] = stat_var *
                std::exp(-std::fabs(time - times[i]) / tau);
        }
        return dot(c, alpha_copy);
    };

    auto variance_at = [times, inverse_copy, n, stat_var, tau](double time) {
        Vector c(n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            c[i] = stat_var *
                std::exp(-std::fabs(time - times[i]) / tau);
        }
        const Vector solved = mat_vec(inverse_copy, c);
        double variance = stat_var - dot(c, solved);
        if (variance < 0.0) variance = 0.0;
        return variance;
    };

    const double last_time = times.back();
    const double reference_mu = mean_at(last_time);
    const double reference_sd = std::sqrt(variance_at(last_time));
    if (!finite_value(reference_mu) || !finite_value(reference_sd)) {
        return MethodOutcome::refuse("ou-kalman correction is not finite");
    }

    MethodOutcome outcome;
    outcome.accepted = true;
    outcome.time_varying = true;
    outcome.log_correction = mean_at;
    outcome.has_reference = true;
    outcome.reference_time_seconds = last_time;
    outcome.reference_log_factor = reference_mu;
    outcome.reference_low_log = reference_mu - kZ90 * reference_sd;
    outcome.reference_high_log = reference_mu + kZ90 * reference_sd;
    outcome.notes.push_back(
        "retrospective OU correction; time-varying, not a constant factor");
    return outcome;
}

}  // namespace hrt::infer
