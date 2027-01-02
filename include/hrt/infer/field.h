#pragma once

#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

#include "hrt/infer/constants.h"

namespace hrt::infer {

// Clearance field: 21 log-spaced knots over k in [0.5, 2]; log-concentration
// is linearly interpolated in ln(k) and clamped outside the knot range.
class ClearanceField {
public:
    using LogConcentrationFn = std::function<double(double k, double time_seconds)>;

    ClearanceField() = default;

    ClearanceField(LogConcentrationFn fn, std::vector<double> times)
        : fn_(std::move(fn)), times_(std::move(times)) {
        const double low_log = -0.6931471805599453;
        const double high_log = 0.6931471805599453;
        const double step = (high_log - low_log) /
                            static_cast<double>(kClearanceKnotCount - 1);
        log_k_.resize(static_cast<std::size_t>(kClearanceKnotCount));
        grid_.assign(static_cast<std::size_t>(kClearanceKnotCount),
                     std::vector<double>(times_.size(), 0.0));
        for (std::size_t i = 0; i < log_k_.size(); ++i) {
            log_k_[i] = low_log + step * static_cast<double>(i);
            const double k = std::exp(log_k_[i]);
            for (std::size_t j = 0; j < times_.size(); ++j) {
                grid_[i][j] = fn_(k, times_[j]);
            }
        }
        log_step_ = step;
    }

    double log_conc(std::size_t knot, std::size_t sample) const {
        return grid_[knot][sample];
    }

    double knot_log_k(std::size_t knot) const { return log_k_[knot]; }

    double interpolate(double log_k, std::size_t sample) const {
        if (grid_.empty() || times_.empty() || sample >= times_.size()) return -INFINITY;
        const double low_log = log_k_.front();
        const double high_log = log_k_.back();
        const double clamped = log_k < low_log ? low_log : (log_k > high_log ? high_log : log_k);
        const double position = (clamped - low_log) / log_step_;
        std::size_t index = static_cast<std::size_t>(std::floor(position));
        if (index >= log_k_.size() - 1) index = log_k_.size() - 2;
        const double frac = position - static_cast<double>(index);
        const double a = grid_[index][sample];
        const double b = grid_[index + 1][sample];
        return a + frac * (b - a);
    }

private:
    LogConcentrationFn fn_;
    std::vector<double> times_;
    std::vector<double> log_k_;
    std::vector<std::vector<double>> grid_;
    double log_step_{1.0};
};

}  // namespace hrt::infer
