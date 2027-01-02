#pragma once

#include <cmath>

namespace hrt::infer {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kZ90 = 1.6448536269514722;
inline constexpr double kMeasSigma = 0.13;
inline constexpr double kClusterGapSeconds = 6.0 * 3600.0;
inline constexpr double kOuTauSeconds = 336.0 * 3600.0;
inline constexpr double kOuStationarySd = 0.5;
inline constexpr double kOuStationaryVar = kOuStationarySd * kOuStationarySd;
inline constexpr double kDefaultPriorSdS = 0.5;
inline constexpr double kDefaultPriorSdK = 0.35;
inline constexpr double kDefaultPriorSdRho = 0.5;
inline constexpr double kDefaultPriorSdAA = 1.0;
inline constexpr double kStudentNu = 4.0;
inline constexpr double kFullBayesStudentScaleS = 0.5;
inline constexpr double kLogFactorMin = -4.605170185988091;  // ln(0.01)
inline constexpr double kLogFactorMax = 4.605170185988091;   // ln(100)
inline constexpr double kCorrectionMin = 0.01;
inline constexpr double kCorrectionMax = 100.0;
inline constexpr double kBoundTouchTolerance = 0.001;
inline constexpr double kClearanceKnotMin = 0.5;
inline constexpr double kClearanceKnotMax = 2.0;
inline constexpr int kClearanceKnotCount = 21;
inline constexpr double kClusterGapHours = 6.0;
inline constexpr double kDriftTauSeconds[3] = {336.0 * 3600.0, 2160.0 * 3600.0,
                                              8760.0 * 3600.0};
inline constexpr double kDriftShares[2] = {0.25, 0.5};
inline constexpr double kAssayFloorPgMl = 5.0;
inline constexpr double kDrawTimeSdSeconds = 3600.0;
inline constexpr double kLocalSlopeStepSeconds = 0.25 * 3600.0;
inline constexpr double kMaxLabSd = 2.0;
inline constexpr double kMaxIterations = 100.0;

// Parameter log-bounds: s, k, rho, aa (natural log).
inline constexpr double kLogSMin = -1.3862943611198906;  // ln(0.25)
inline constexpr double kLogSMax = 1.3862943611198906;   // ln(4)
inline constexpr double kLogKMin = -0.6931471805599453;  // ln(0.5)
inline constexpr double kLogKMax = 0.6931471805599453;   // ln(2)
inline constexpr double kLogRhoMin = kLogSMin;
inline constexpr double kLogRhoMax = kLogSMax;
inline constexpr double kLogAAMin = -2.995732273553991;  // ln(0.05)
inline constexpr double kLogAAMax = 0.0;

inline constexpr double kLogRangeS = kLogSMax - kLogSMin;
inline constexpr double kLogRangeK = kLogKMax - kLogKMin;
inline constexpr double kLogRangeRho = kLogRhoMax - kLogRhoMin;
inline constexpr double kLogRangeAA = kLogAAMax - kLogAAMin;

inline double clamp_value(double x, double lo, double hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

inline double clamp_factor(double log_factor) {
    return std::exp(clamp_value(log_factor, kLogFactorMin, kLogFactorMax));
}

inline bool finite_value(double x) { return std::isfinite(x); }

inline double log_prior_normal(double x, double mean, double sd) {
    const double z = (x - mean) / sd;
    return -0.5 * z * z - std::log(sd) - 0.5 * std::log(2.0 * kPi);
}

inline double log_prior_student_t(double x, double nu, double scale) {
    return std::lgamma(0.5 * (nu + 1.0)) - std::lgamma(0.5 * nu) -
           0.5 * std::log(nu * kPi) - std::log(scale) -
           0.5 * (nu + 1.0) * std::log(1.0 + (x * x) / (nu * scale * scale));
}

}  // namespace hrt::infer
