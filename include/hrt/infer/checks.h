#pragma once

#include <cmath>
#include <cstddef>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/time.h"
#include "hrt/infer/constants.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

inline std::string format_log_value(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(3) << value;
    return out.str();
}

inline FactorInterval make_factor_interval(
    std::string name, double estimate_log, double low_log, double high_log,
    double low_bound, double high_bound, double prior_sigma,
    std::string prior_label, double tolerance = kBoundTouchTolerance) {
    const double estimate = clamp_value(estimate_log, low_bound, high_bound);
    const double low = clamp_value(low_log, low_bound, high_bound);
    const double high = clamp_value(high_log, low_bound, high_bound);
    return FactorInterval{
        std::move(name), estimate, low, high, low_bound, high_bound, prior_sigma,
        std::move(prior_label),
        touches_bound(estimate, low_bound, high_bound, tolerance) ||
            touches_bound(low, low_bound, high_bound, tolerance) ||
            touches_bound(high, low_bound, high_bound, tolerance)};
}

inline std::string width_refusal(const std::vector<FactorInterval>& factors) {
    for (const FactorInterval& factor : factors) {
        const double width = factor.high_log - factor.low_log;
        const double limit = 0.5 * (factor.high_bound - factor.low_bound);
        if (width > limit) {
            return "factor " + factor.name +
                   " is not identifiable: 90% interval width " +
                   format_log_value(width) + " log exceeds " +
                   format_log_value(limit) + " log limit";
        }
    }
    return "";
}

inline double clearance_log_knot(std::size_t index) {
    const double lo = std::log(kClearanceKnotMin);
    const double hi = std::log(kClearanceKnotMax);
    return lo + (hi - lo) * static_cast<double>(index) /
                    static_cast<double>(kClearanceKnotCount - 1);
}


inline Fp display_factor_from_log(double log_value) {
    const double factor = std::exp(clamp_value(log_value, kLogFactorMin, kLogFactorMax));
    return Fp::from_raw(static_cast<Fp::Raw>(std::llround(factor * 4294967296.0)));
}

inline Fp quantized_correction_from_log(double log_value) {
    const double factor = clamp_factor(log_value);
    return Fp::from_raw(static_cast<Fp::Raw>(std::llround(factor * 4294967296.0)));
}

inline std::string format_weight(double value) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(4);
    out << value;
    return out.str();
}

inline std::string inference_assumptions(std::string_view method_id, bool fit_rho = false,
                                         bool fit_aa = false) {
    if (method_id == "hybrid-mipd") {
        return "factors s in [0.25, 4], k in [0.5, 2]; priors ln s ~ N(0, 0.5^2), ln k ~ "
               "N(0, 0.35^2); observation log SD 0.13; Student-t likelihood (nu=4); clearance "
               "field 21 log-spaced knots on [0.5, 2]; Laplace covariance intervals.";
    }
    if (method_id == "ekf") {
        return "factors s in [0.25, 4], k in [0.5, 2]; priors ln s ~ N(0, 0.5^2), ln k ~ "
               "N(0, 0.35^2); observation log SD 0.13; process noise ln(1.01)^2 and "
               "ln(1.005)^2 per lab; clearance field 21 knots on [0.5, 2].";
    }
    if (method_id == "ou-kalman") {
        return "baseline s=1, k=1; OU stationary SD 0.5, correlation time 336 h; observation "
               "log SD 0.13; retrospective Gaussian-process (OU) posterior.";
    }
    if (method_id == "full-bayes") {
        std::string text =
            "ln s ~ Student-t(nu=4, scale 0.5) on [0.25, 4]; ln k ~ N(0, 0.35^2) on "
            "[0.5, 2]; ";
        if (fit_rho) text += "ln rho ~ N(0, 0.5^2) on [0.25, 4]; ";
        if (fit_aa) text += "ln aa ~ N(0, 1.0^2) on [0.05, 1]; ";
        text += "observation log SD sqrt(0.13^2 + (5/obs)^2 + (1h*slope)^2) capped at 2; "
                "drift hypotheses: no drift prior 1/3, six drift states tau {336, 2160, "
                "8760} h x share {0.25, 0.5} prior 1/9 each; Laplace approximation.";
        return text;
    }
    return "bounded fixed log2 grid calibration.";
}


inline Fp quantized_correction_at(const MethodOutcome& outcome, Instant at) {
    if (!outcome.log_correction) return Fp::one();
    return quantized_correction_from_log(outcome.log_correction(static_cast<double>(at.seconds)));
}

}  // namespace hrt::infer
