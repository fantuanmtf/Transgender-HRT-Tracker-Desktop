#pragma once

#include <string>
#include <utility>
#include <vector>

#include "hrt/base/decimal_format.h"
#include "hrt/base/fp.h"
#include "hrt/infer/checks.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

inline std::string format_inference_reference(const MethodOutcome& outcome) {
    if (!outcome.has_reference) return "";
    return "Latest-lab correction factor: " +
           format_fp_decimal(display_factor_from_log(outcome.reference_log_factor), 3) +
           ", 90% interval [" +
           format_fp_decimal(display_factor_from_log(outcome.reference_low_log), 3) +

           ", " +
           format_fp_decimal(display_factor_from_log(outcome.reference_high_log), 3) + "].";
}

inline std::vector<std::string> format_inference_hypotheses(
    const MethodOutcome& outcome) {
    std::vector<std::string> lines;
    lines.reserve(outcome.hypothesis_weights.size());
    for (const auto& entry : outcome.hypothesis_weights) {
        lines.push_back(entry.first + ": " + format_weight(entry.second));
    }
    return lines;
}

inline std::string format_log_factor_display(double log_value) {
    return format_fp_decimal(display_factor_from_log(log_value), 3);
}

}  // namespace hrt::infer
