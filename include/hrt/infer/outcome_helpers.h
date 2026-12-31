#pragma once

#include <string_view>

#include "hrt/base/fp.h"
#include "hrt/infer/checks.h"
#include "hrt/infer/types.h"
#include "hrt/infer/predict.h"

namespace hrt::infer {

inline Fp factor_display_value(const MethodOutcome& outcome, std::string_view name,
                               bool* found = nullptr) {
    if (found != nullptr) *found = false;
    for (const FactorInterval& factor : outcome.factors) {
        if (factor.name == name) {
            if (found != nullptr) *found = true;
            return display_factor_from_log(factor.estimate_log);
        }
    }
    return Fp::one();
}

inline std::string inference_uncertainty_note(std::string_view method_id) {
    if (method_id == "ou-kalman") {
        return "Uncertainty: OU posterior intervals are model-based; the correction "
               "factor varies with time.";
    }
    if (method_id == "full-bayes") {
        return "Uncertainty: Laplace approximation, model-based uncertainty; drift "
               "interval excludes parameter uncertainty.";
    }
    return "Uncertainty: intervals are model-based 90% credible intervals from a "
           "Laplace/linearized approximation; they are not clinical confidence intervals.";
}

inline double factor_log_value(const MethodOutcome& outcome, std::string_view name) {
    for (const FactorInterval& factor : outcome.factors) {
        if (factor.name == name) return factor.estimate_log;
    }
    return 0.0;
}

inline Fp pd_field_factor_at(const Predictor& predictor, double log_k, Instant at) {
    if (log_k == 0.0) return Fp::one();
    const double t = static_cast<double>(at.seconds);
    double hi = 0.0;
    double lo = 0.0;
    if (!predictor.log_pd_t(0.0, log_k, 0.0, 0.0, false, 0.0, &t, 1, &hi) ||
        !predictor.log_pd_t(0.0, 0.0, 0.0, 0.0, false, 0.0, &t, 1, &lo)) {
        return Fp::max();
    }
    const double delta = hi - lo;
    if (!std::isfinite(delta)) return Fp::max();
    if (delta > 20.0) return Fp::max();
    if (delta < -30.0) return Fp::zero();
    return Fp::from_raw(static_cast<std::int64_t>(std::llround(std::exp(delta) * 4294967296.0)));
}

}  // namespace hrt::infer
