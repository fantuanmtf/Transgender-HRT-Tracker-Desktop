#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace hrt::infer {

using LogPredictFn = std::function<bool(const double* theta, std::size_t theta_len,
                                         const double* times_seconds, std::size_t count,
                                         double* out_log_pred)>;

struct InferenceProblem {
    std::vector<double> times;        // seconds, sorted ascending
    std::vector<double> obs_values;   // pg/mL, positive
    std::vector<double> log_obs;      // ln(obs_values)
    std::size_t cluster_count{0};
    LogPredictFn log_predict;         // param theta -> ln prediction at arbitrary times
    std::size_t k_param_index{1};
};

struct FactorInterval {
    std::string name;
    double estimate_log{0.0};
    double low_log{0.0};
    double high_log{0.0};
    double low_bound{0.0};
    double high_bound{0.0};
    double prior_sigma{0.0};
    std::string prior_label;
    bool bound_contact{false};
};

struct MethodOutcome {
    bool accepted{false};
    std::string refusal_reason;
    std::vector<FactorInterval> factors;
    std::vector<std::pair<std::string, double>> hypothesis_weights;
    std::vector<std::string> notes;
    bool time_varying{false};
    std::function<double(double)> log_correction;
    bool has_reference{false};
    double reference_time_seconds{0.0};
    double reference_log_factor{0.0};
    double reference_low_log{0.0};
    double reference_high_log{0.0};

    static MethodOutcome refuse(std::string reason) {
        MethodOutcome out;
        out.accepted = false;
        out.refusal_reason = std::move(reason);
        return out;
    }
};

inline bool touches_bound(double value, double low, double high,
                          double tolerance) {
    return value - low <= tolerance || high - value <= tolerance;
}

inline std::size_t count_clusters(const std::vector<double>& times) {
    if (times.empty()) return 0;
    std::size_t clusters = 1;
    for (std::size_t i = 1; i < times.size(); ++i) {
        if (times[i] - times[i - 1] > 6.0 * 3600.0) ++clusters;
    }
    return clusters;
}

}  // namespace hrt::infer
