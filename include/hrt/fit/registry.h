#pragma once

#include <span>

#include "hrt/fit/exposure.h"
#include "hrt/fit/exposure_ke.h"
#include "hrt/fit/method.h"

namespace hrt {

namespace fit_detail {

inline const CalibrationFactorSpec kExposureFactor{
    "s", Fp::from_int(-2), Fp::from_int(2), Fp::from_ratio(3, 4), 257};
inline const CalibrationFactorSpec kExposureKeFactors[] = {
    CalibrationFactorSpec{"s", Fp::from_int(-2), Fp::from_int(2), Fp::from_ratio(3, 4), 257},
    CalibrationFactorSpec{"k", Fp::from_int(-1), Fp::from_int(1), Fp::from_ratio(1, 2), 65}};
inline const CalibrationMethodSpec kMethods[] = {
    CalibrationMethodSpec{
        CalibrationMethod::exposure,
        "exposure",
        "Exposure multiplier",
        "Bounded single multiplicative exposure factor.",
        std::span<const CalibrationFactorSpec>(&kExposureFactor, 1),
        2,
        1,
        evaluate_exposure},
    CalibrationMethodSpec{
        CalibrationMethod::exposure_ke,
        "exposure-ke",
        "Exposure and elimination",
        "Bounded exposure multiplier and elimination-rate multiplier.",
        kExposureKeFactors,
        4,
        2,
        evaluate_exposure_ke}};

}  // namespace fit_detail

inline std::span<const CalibrationMethodSpec> calibration_methods() {
    return std::span<const CalibrationMethodSpec>(fit_detail::kMethods, 2);
}

inline const CalibrationMethodSpec* find_calibration_method(std::string_view id) {
    for (const CalibrationMethodSpec& method : fit_detail::kMethods) {
        if (method.id == id) return &method;
    }
    return nullptr;
}

inline const CalibrationMethodSpec* find_calibration_method(CalibrationMethod method) {
    for (const CalibrationMethodSpec& spec : fit_detail::kMethods) {
        if (spec.method == method) return &spec;
    }
    return nullptr;
}

}  // namespace hrt
