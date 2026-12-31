#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/infer/ekf.h"
#include "hrt/infer/full_bayes.h"
#include "hrt/infer/mipd.h"
#include "hrt/infer/ou_kalman.h"
#include "hrt/infer/predict.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

struct InferenceObservation {
    std::uint64_t id{0};
    Instant at{};
    std::int64_t value_hundredths{0};
};

inline double instant_seconds_value(Instant at) {
    return static_cast<double>(at.seconds);
}

struct InferenceRequest {
    std::string method_id;
    Analyte analyte{Analyte::estradiol};
    bool pd_model{false};
    bool fit_rho{false};
    bool fit_aa{false};
    bool has_aa{false};
    Instant aa_start{};
    std::size_t min_labs{3};
    std::size_t min_clusters{3};
};

inline MethodOutcome run_inference_method(
    const Predictor& predictor, const InferenceRequest& request,
    std::span<const InferenceObservation> observations) {
    std::vector<InferenceObservation> ordered(observations.begin(), observations.end());
    std::sort(ordered.begin(), ordered.end(),
              [](const InferenceObservation& a, const InferenceObservation& b) {
                  if (a.at.seconds != b.at.seconds) return a.at.seconds < b.at.seconds;
                  return a.id < b.id;
              });

    InferenceProblem problem;
    problem.obs_values.reserve(ordered.size());
    problem.log_obs.reserve(ordered.size());
    problem.times.reserve(ordered.size());
    for (const auto& observation : ordered) {
        problem.times.push_back(static_cast<double>(observation.at.seconds));
        const double value = static_cast<double>(observation.value_hundredths) / 100.0;
        problem.obs_values.push_back(value);
        problem.log_obs.push_back(std::log(value));
    }
    problem.cluster_count = count_clusters(problem.times);
    problem.k_param_index = 1;

    const double aa_start_seconds = static_cast<double>(request.aa_start.seconds);
    const bool e2_or_standard = !request.pd_model || request.analyte == Analyte::estradiol;
    problem.log_predict = [&predictor, &request, e2_or_standard,
                           aa_start_seconds](const double* theta, std::size_t theta_len,
                                             const double* times, std::size_t count,
                                             double* out) {
        if (theta_len < 2) return false;
        if (e2_or_standard) {
            if (request.pd_model) {
                return predictor.log_pd_e2(theta[0], theta[1], times, count, out);
            }
            return predictor.log_standard(request.analyte, theta[0], theta[1], times,
                                          count, out);
        }
        if (theta_len == 2) {
            return predictor.log_pd_t(theta[0], theta[1], 0.0, 0.0, false,
                                      aa_start_seconds, times, count, out);
        }
        const double log_rho = theta[2];
        const bool has_aa = theta_len >= 4 && request.fit_aa;
        const double log_aa = has_aa ? theta[3] : 0.0;
        return predictor.log_pd_t(theta[0], theta[1], log_rho, log_aa, has_aa,
                                  aa_start_seconds, times, count, out);
    };

    if (request.method_id == "hybrid-mipd") return evaluate_hybrid_mipd(problem);
    if (request.method_id == "ekf") return evaluate_ekf(problem);
    if (request.method_id == "ou-kalman") return evaluate_ou_kalman(problem);
    if (request.method_id == "full-bayes") {
        FullBayesOptions options;
        options.pd_model = request.pd_model;
        options.fit_rho = request.fit_rho;
        options.fit_aa = request.fit_aa;
        options.min_labs = request.min_labs;
        options.min_clusters = request.min_clusters;
        return evaluate_full_bayes(problem, options);
    }
    return MethodOutcome::refuse("unknown inference method: " + request.method_id);
}

}  // namespace hrt::infer
