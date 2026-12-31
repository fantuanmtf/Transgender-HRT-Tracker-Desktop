#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <vector>

#include "hrt/infer/matrix.h"

namespace hrt::infer {

struct OptimizationResult {
    bool ok{false};
    Vector x;
    double value{std::numeric_limits<double>::infinity()};
    int iterations{0};
};

using ObjectiveFn = std::function<double(const Vector&)>;

inline bool values_finite(const Vector& x) {
    for (double value : x) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

inline void clamp_to_bounds(Vector& x, const Vector& lows, const Vector& highs) {
    for (std::size_t i = 0; i < x.size() && i < lows.size() && i < highs.size(); ++i) {
        if (x[i] < lows[i]) x[i] = lows[i];
        if (x[i] > highs[i]) x[i] = highs[i];
    }
}

inline double numeric_derivative(const ObjectiveFn& f, const Vector& x, std::size_t index,
                                 const Vector& lows, const Vector& highs) {
    const double step = 1e-6;
    Vector plus = x;
    Vector minus = x;
    const bool can_plus = x[index] + step <= highs[index];
    const bool can_minus = x[index] - step >= lows[index];
    if (can_plus && can_minus) {
        plus[index] = x[index] + step;
        minus[index] = x[index] - step;
        return (f(plus) - f(minus)) / (2.0 * step);
    }
    if (can_plus) {
        plus[index] = x[index] + step;
        return (f(plus) - f(x)) / step;
    }
    minus[index] = x[index] - step;
    return (f(x) - f(minus)) / step;
}

// Deterministic bounded BFGS with finite-difference gradients and backtracking.
inline OptimizationResult minimize_bfgs(const ObjectiveFn& f, Vector x0, const Vector& lows,
                                        const Vector& highs, int max_iterations = 100,
                                        double tolerance = 1e-7) {
    OptimizationResult result;
    const std::size_t n = x0.size();
    if (n == 0 || lows.size() != n || highs.size() != n) return result;
    clamp_to_bounds(x0, lows, highs);
    Vector x = x0;
    double fx = f(x);
    if (!std::isfinite(fx)) return result;
    Matrix h = identity_matrix(n);
    for (int iter = 0; iter < max_iterations; ++iter) {
        Vector grad(n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            grad[i] = numeric_derivative(f, x, i, lows, highs);
            if (!std::isfinite(grad[i])) return result;
        }
        bool at_bound = true;
        for (std::size_t i = 0; i < n; ++i) {
            const bool blocked_low = x[i] <= lows[i] + 1e-12 && grad[i] > 0.0;
            const bool blocked_high = x[i] >= highs[i] - 1e-12 && grad[i] < 0.0;
            if (!blocked_low && !blocked_high) at_bound = false;
        }
        if (at_bound) {
            result = OptimizationResult{true, x, fx, iter};
            return result;
        }
        Vector direction = mat_vec(h, grad);
        for (double& value : direction) value = -value;
        double slope = 0.0;
        for (std::size_t i = 0; i < n; ++i) slope += direction[i] * grad[i];
        if (!(slope < 0.0)) {
            h = identity_matrix(n);
            for (double& value : direction) value = -value;
            slope = -dot(grad, grad);
            direction.assign(n, 0.0);
            for (std::size_t i = 0; i < n; ++i) direction[i] = -grad[i];
        }
        double step = 1.0;
        Vector candidate = x;
        double fcandidate = fx;
        bool accepted = false;
        for (int ls = 0; ls < 45; ++ls) {
            candidate = x;
            for (std::size_t i = 0; i < n; ++i) {
                candidate[i] = x[i] + step * direction[i];
            }
            clamp_to_bounds(candidate, lows, highs);
            fcandidate = f(candidate);
            if (std::isfinite(fcandidate) &&
                fcandidate <= fx + 1e-4 * step * slope) {
                accepted = true;
                break;
            }
            step *= 0.5;
        }
        if (!accepted) {
            result = OptimizationResult{std::isfinite(fx), x, fx, iter};
            return result;
        }
        Vector s = candidate;
        for (std::size_t i = 0; i < n; ++i) s[i] -= x[i];
        double max_step = 0.0;
        for (double value : s) max_step = std::max(max_step, std::fabs(value));
        Vector next_grad(n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            next_grad[i] = numeric_derivative(f, candidate, i, lows, highs);
        }
        Vector y = next_grad;
        for (std::size_t i = 0; i < n; ++i) y[i] -= grad[i];
        const double sy = dot(s, y);
        if (sy > 1e-12) {
            Vector hs = mat_vec(h, s);
            const double s_hs = dot(s, hs);
            if (s_hs > 1e-12) {
                for (std::size_t i = 0; i < n; ++i) {
                    for (std::size_t j = 0; j < n; ++j) {
                        h[i][j] += (sy + s_hs) / (sy * sy) * s[i] * s[j] -
                                   (hs[i] * s[j] + hs[j] * s[i]) / sy;
                    }
                }
            }
        } else {
            h = identity_matrix(n);
        }
        x = candidate;
        fx = fcandidate;
        if (max_step < tolerance) {
            result = OptimizationResult{true, x, fx, iter + 1};
            return result;
        }
    }
    result = OptimizationResult{std::isfinite(fx), x, fx, max_iterations};
    return result;
}

// Numeric Hessian in log-parameter space with one-sided differences at bounds.
inline Matrix numeric_hessian(const ObjectiveFn& f, const Vector& x, const Vector& lows,
                              const Vector& highs, double step = 1e-4) {
    const std::size_t n = x.size();
    Matrix hessian(n, Vector(n, 0.0));
    const double fx = f(x);
    for (std::size_t i = 0; i < n; ++i) {
        const bool at_low = x[i] - step < lows[i];
        const bool at_high = x[i] + step > highs[i];
        if (!at_low && !at_high) {
            Vector xp = x, xm = x;
            xp[i] += step;
            xm[i] -= step;
            hessian[i][i] = (f(xp) + f(xm) - 2.0 * fx) / (step * step);
        } else if (at_low) {
            Vector xp = x, xp2 = x;
            xp[i] += step;
            xp2[i] += 2.0 * step;
            if (xp2[i] <= highs[i]) {
                hessian[i][i] = (f(xp2) + fx - 2.0 * f(xp)) / (step * step);
            } else {
                Vector xm = x;
                xm[i] -= step;
                hessian[i][i] = (f(xm) + fx - 2.0 * f(xp)) / (step * step);
            }
        } else {
            Vector xm = x, xm2 = x;
            xm[i] -= step;
            xm2[i] -= 2.0 * step;
            if (xm2[i] >= lows[i]) {
                hessian[i][i] = (f(xm2) + fx - 2.0 * f(xm)) / (step * step);
            } else {
                Vector xp = x;
                xp[i] += step;
                hessian[i][i] = (f(xp) + fx - 2.0 * f(xm)) / (step * step);
            }
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            double fi = 1.0;
            double fj = 1.0;
            if (x[i] + step > highs[i]) fi = -1.0;
            if (x[j] + step > highs[j]) fj = -1.0;
            Vector pp = x, pm = x, mp = x, mm = x;
            pp[i] += fi * step;
            pp[j] += fj * step;
            pm[i] += fi * step;
            pm[j] -= fj * step;
            mp[i] -= fi * step;
            mp[j] += fj * step;
            mm[i] -= fi * step;
            mm[j] -= fj * step;
            const double cross = (f(pp) - f(pm) - f(mp) + f(mm)) / (4.0 * step * step);
            hessian[i][j] = cross;
            hessian[j][i] = cross;
        }
    }
    for (auto& row : hessian) {
        for (double& value : row) {
            if (!std::isfinite(value)) value = 0.0;
        }
    }
    return hessian;
}

}  // namespace hrt::infer
