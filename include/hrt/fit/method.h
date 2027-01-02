#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/pk/analyte_predictor.h"

namespace hrt {

enum class CalibrationMethod {
    exposure,
    exposure_ke,
    hybrid_mipd,
    ekf,
    ou_kalman,
    full_bayes,
};

inline std::string_view to_string(CalibrationMethod method) {
    switch (method) {
        case CalibrationMethod::exposure:
            return "exposure";
        case CalibrationMethod::exposure_ke:
            return "exposure-ke";
        case CalibrationMethod::hybrid_mipd:
            return "hybrid-mipd";
        case CalibrationMethod::ekf:
            return "ekf";
        case CalibrationMethod::ou_kalman:
            return "ou-kalman";
        case CalibrationMethod::full_bayes:
            return "full-bayes";
    }
    return "unknown";
}

inline Result<CalibrationMethod> parse_calibration_method(std::string_view id) {
    if (id == "exposure") return Result<CalibrationMethod>::ok(CalibrationMethod::exposure);
    if (id == "exposure-ke") return Result<CalibrationMethod>::ok(CalibrationMethod::exposure_ke);
    if (id == "hybrid-mipd") return Result<CalibrationMethod>::ok(CalibrationMethod::hybrid_mipd);
    if (id == "ekf") return Result<CalibrationMethod>::ok(CalibrationMethod::ekf);
    if (id == "ou-kalman") return Result<CalibrationMethod>::ok(CalibrationMethod::ou_kalman);
    if (id == "full-bayes") return Result<CalibrationMethod>::ok(CalibrationMethod::full_bayes);
    return Result<CalibrationMethod>::err(ErrorCode::invalid_argument,
                                          "unknown calibration method: " + std::string(id) +
                                              " (expected exposure, exposure-ke, hybrid-mipd, ekf, ou-kalman, or full-bayes)");
}

struct CalibrationFactorSpec {
    std::string_view name;
    Fp t_min;
    Fp t_max;
    Fp prior_sigma;
    std::size_t grid_points;
};

struct CalibrationObservation {
    Instant at;
    Fp measured;
};

struct CalibrationInput {
    std::span<const ResolvedDose> doses;
    Analyte analyte;
    std::span<const CalibrationObservation> observations;
};

struct CalibrationFactorEstimate {
    Fp estimate_t;
    Fp low_t;
    Fp high_t;
    bool bound_contact;
};

struct CalibrationEvaluation {
    bool has_valid_grid;
    std::vector<CalibrationFactorEstimate> factors;
};

struct CalibrationMethodSpec;
using CalibrationEvaluator = Result<CalibrationEvaluation> (*)(
    const CalibrationMethodSpec&, const CalibrationInput&);

struct CalibrationMethodSpec {
    CalibrationMethod method;
    std::string_view id;
    std::string_view display_name;
    std::string_view description;
    std::span<const CalibrationFactorSpec> factors;
    std::size_t min_usable_labs;
    std::size_t min_distinct_times;
    CalibrationEvaluator evaluate;
};

Result<CalibrationEvaluation> evaluate_exposure(
    const CalibrationMethodSpec& spec, const CalibrationInput& input);
Result<CalibrationEvaluation> evaluate_exposure_ke(
    const CalibrationMethodSpec& spec, const CalibrationInput& input);

}  // namespace hrt
