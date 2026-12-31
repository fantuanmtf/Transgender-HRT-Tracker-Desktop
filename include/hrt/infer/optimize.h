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
    const auto in_bounds = [&](const Vector& v) {
        for (std::size_t i = 0; i < n; ++i) {
            if (v[i] < lows[i] - 1e-12 || v[i] > highs[i] + 1e-12) return false;
        }
        return true;
    };
    const auto eval = [&](const Vector& v) {
        return in_bounds(v) ? f(v) : std::numeric_limits<double>::infinity();
    };
    for (std::size_t i = 0; i < n; ++i) {
        Vector xp = x, xm = x;
        xp[i] += step;
        xm[i] -= step;
        if (in_bounds(xp) && in_bounds(xm)) {
            hessian[i][i] = (eval(xp) + eval(xm) - 2.0 * fx) / (step * step);
        } else if (in_bounds(xp) && in_bounds([&] { Vector q = x; q[i] += 2.0 * step; return q; }())) {
            Vector xp2 = x; xp2[i] += 2.0 * step;
            hessian[i][i] = (eval(xp2) + fx - 2.0 * eval(xp)) / (step * step);
        } else if (in_bounds(xm) && in_bounds([&] { Vector q = x; q[i] -= 2.0 * step; return q; }())) {
            Vector xm2 = x; xm2[i] -= 2.0 * step;
            hessian[i][i] = (eval(xm2) + fx - 2.0 * eval(xm)) / (step * step);
        } else {
            Vector xp2 = x, xm2 = x;
            xp2[i] += 2.0 * step; xm2[i] -= 2.0 * step;
            if (in_bounds(xp) && in_bounds(xm2)) {
                hessian[i][i] = (eval(xp2) + fx - 2.0 * eval(xp)) / (step * step);
            } else if (in_bounds(xm) && in_bounds(xp2)) {
                hessian[i][i] = (eval(xm2) + fx - 2.0 * eval(xm)) / (step * step);
            } else {
                hessian[i][i] = std::numeric_limits<double>::quiet_NaN();
            }
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            Vector pp = x, pm = x, mp = x, mm = x;
            pp[i] += step; pp[j] += step;
            pm[i] += step; pm[j] -= step;
            mp[i] -= step; mp[j] += step;
            mm[i] -= step; mm[j] -= step;
            double cross = std::numeric_limits<double>::quiet_NaN();
            if (in_bounds(pp) && in_bounds(pm) && in_bounds(mp) && in_bounds(mm)) {
                cross = (eval(pp) - eval(pm) - eval(mp) + eval(mm)) / (4.0 * step * step);
            } else {
                const bool ip = in_bounds([&] { Vector q = x; q[i] += step; return q; }());
                const bool im = in_bounds([&] { Vector q = x; q[i] -= step; return q; }());
                const bool jp = in_bounds([&] { Vector q = x; q[j] += step; return q; }());
                const bool jm = in_bounds([&] { Vector q = x; q[j] -= step; return q; }());
                if (ip && jp && in_bounds([&] { Vector q = x; q[i] += step; q[j] += step; return q; }())) {
                    Vector qij = x, qi = x, qj = x;
                    qij[i] += step; qij[j] += step; qi[i] += step; qj[j] += step;
                    cross = (eval(qij) - eval(qi) - eval(qj) + fx) / (step * step);
                } else if (im && jm && in_bounds([&] { Vector q = x; q[i] -= step; q[j] -= step; return q; }())) {
                    Vector qij = x, qi = x, qj = x;
                    qij[i] -= step; qij[j] -= step; qi[i] -= step; qj[j] -= step;
                    cross = (eval(qij) - eval(qi) - eval(qj) + fx) / (step * step);
                } else if (ip && jm && in_bounds([&] { Vector q = x; q[i] += step; q[j] -= step; return q; }())) {
                    Vector qij = x, qi = x, qj = x;
                    qij[i] += step; qij[j] -= step; qi[i] += step; qj[j] -= step;
                    cross = (eval(qij) - eval(qi) - eval(qj) + fx) / (step * step);
                } else if (im && jp && in_bounds([&] { Vector q = x; q[i] -= step; q[j] += step; return q; }())) {
                    Vector qij = x, qi = x, qj = x;
                    qij[i] -= step; qij[j] += step; qi[i] -= step; qj[j] += step;
                    cross = (eval(qij) - eval(qi) - eval(qj) + fx) / (step * step);
                } else if (ip && jp && jm) {
                    Vector qpp = x, qpm = x, qp = x, qm = x;
                    qpp[i] += step; qpp[j] += step;
                    qpm[i] += step; qpm[j] -= step;
                    qp[i] += step; qm[j] -= step;
                    cross = (eval(qpp) - eval(qpm) - eval(qp) + eval(qm)) / (2.0 * step * step);
                } else if (im && jp && jm) {
                    Vector qmp = x, qmm = x, qp = x, qm = x;
                    qmp[i] -= step; qmp[j] += step;
                    qmm[i] -= step; qmm[j] -= step;
                    qp[j] += step; qm[j] -= step;
                    cross = (eval(qmp) - eval(qmm) - eval(qp) + eval(qm)) / (2.0 * step * step);
                }
            }
            if (!std::isfinite(cross)) cross = std::numeric_limits<double>::quiet_NaN();
            hessian[i][j] = cross;
            hessian[j][i] = cross;
        }
    }
    return hessian;
}

}  // namespace hrt::infer
