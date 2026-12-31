#pragma once

#include <array>
#include <string>
#include <string_view>

#include "hrt/fit/method.h"

namespace hrt {

struct CalibrationMethodInfo {
    CalibrationMethod method;
    std::string_view id;
    std::string_view name;
    std::string_view description;
    bool inference;
    bool supports_pd;
};

inline const std::array<CalibrationMethodInfo, 6>& calibration_method_infos() {
    static const std::array<CalibrationMethodInfo, 6> methods = {{
        {CalibrationMethod::exposure, "exposure", "Exposure multiplier",
         "Bounded single multiplicative exposure factor.", false, false},
        {CalibrationMethod::exposure_ke, "exposure-ke", "Exposure and elimination",
         "Bounded exposure multiplier and elimination-rate multiplier.", false, false},
        {CalibrationMethod::hybrid_mipd, "hybrid-mipd", "Hybrid-MIPD",
         "Student-t MAP with Laplace intervals.", true, true},
        {CalibrationMethod::ekf, "ekf", "EKF",
         "Bounded filtered causal state estimate.", true, true},
        {CalibrationMethod::ou_kalman, "ou-kalman", "OU-Kalman",
         "Retrospective time-varying OU correction.", true, true},
        {CalibrationMethod::full_bayes, "full-bayes", "Full Bayes",
         "Laplace BMA over drift hypotheses with marginal intervals.", true, true},
    }};
    return methods;
}

inline const CalibrationMethodInfo* find_calibration_method_info(std::string_view id) {
    for (const auto& info : calibration_method_infos()) {
        if (info.id == id) return &info;
    }
    return nullptr;
}

inline std::string calibration_method_expected_list() {
    return "exposure, exposure-ke, hybrid-mipd, ekf, ou-kalman, or full-bayes";
}

inline std::string calibration_method_summary() {
    return "exposure (single exposure factor), exposure-ke (exposure and "
           "elimination factor), hybrid-mipd (Student-t MAP + Laplace), ekf "
           "(filtered causal state), ou-kalman (retrospective OU correction), "
           "full-bayes (Laplace drift-model BMA)";
}

}  // namespace hrt
