#pragma once

#include <string_view>

#include "hrt/base/fp.h"
#include "hrt/infer/checks.h"
#include "hrt/infer/types.h"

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

}  // namespace hrt::infer
