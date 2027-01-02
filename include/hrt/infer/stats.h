#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "hrt/infer/constants.h"

namespace hrt::infer {

inline double normal_cdf(double x) {
    return 0.5 * (1.0 + std::erf(x / std::sqrt(2.0)));
}

inline double mixture_cdf(const std::vector<double>& weights,
                          const std::vector<double>& means,
                          const std::vector<double>& sds, double x) {
    double total = 0.0;
    double cumulative = 0.0;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (!(weights[i] > 0.0)) continue;
        total += weights[i];
        if (sds[i] <= 0.0) {
            if (x >= means[i]) cumulative += weights[i];
        } else {
            cumulative += weights[i] * normal_cdf((x - means[i]) / sds[i]);
        }
    }
    if (!(total > 0.0)) return 0.0;
    return cumulative / total;
}

inline double mixture_quantile(const std::vector<double>& weights,
                               const std::vector<double>& means,
                               const std::vector<double>& sds, double probability) {
    double lo = INFINITY;
    double hi = -INFINITY;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (!(weights[i] > 0.0)) continue;
        lo = std::min(lo, means[i] - 12.0 * std::max(sds[i], 1e-9) - 1.0);
        hi = std::max(hi, means[i] + 12.0 * std::max(sds[i], 1e-9) + 1.0);
    }
    if (!std::isfinite(lo) || !std::isfinite(hi)) return 0.0;
    for (int iter = 0; iter < 200; ++iter) {
        const double mid = 0.5 * (lo + hi);
        if (mixture_cdf(weights, means, sds, mid) < probability) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return 0.5 * (lo + hi);
}

inline double logsumexp(const std::vector<double>& values) {
    double best = -INFINITY;
    for (double value : values) {
        if (value > best) best = value;
    }
    if (!std::isfinite(best)) return best;
    double sum = 0.0;
    for (double value : values) {
        if (std::isfinite(value)) sum += std::exp(value - best);
    }
    return best + std::log(sum);
}

}  // namespace hrt::infer
