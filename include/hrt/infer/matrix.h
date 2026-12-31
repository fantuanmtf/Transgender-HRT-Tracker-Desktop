#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

namespace hrt::infer {

using Vector = std::vector<double>;
using Matrix = std::vector<std::vector<double>>;

inline Matrix identity_matrix(std::size_t n) {
    Matrix out(n, Vector(n, 0.0));
    for (std::size_t i = 0; i < n; ++i) out[i][i] = 1.0;
    return out;
}

inline Vector mat_vec(const Matrix& a, const Vector& x) {
    Vector out(a.size(), 0.0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        for (std::size_t j = 0; j < x.size() && j < a[i].size(); ++j) {
            out[i] += a[i][j] * x[j];
        }
    }
    return out;
}

inline double dot(const Vector& a, const Vector& b) {
    double out = 0.0;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) out += a[i] * b[i];
    return out;
}

// Solves A x = b with partial pivoting. Returns false on singular/nonfinite.
inline bool solve_linear(Matrix a, Vector b, Vector& x) {
    const std::size_t n = b.size();
    if (a.size() != n) return false;
    for (std::size_t i = 0; i < n; ++i) {
        if (a[i].size() != n) return false;
    }
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivot = col;
        double best = std::fabs(a[col][col]);
        for (std::size_t row = col + 1; row < n; ++row) {
            const double value = std::fabs(a[row][col]);
            if (value > best) {
                best = value;
                pivot = row;
            }
        }
        if (!(best > 1e-14) || !std::isfinite(best)) return false;
        if (pivot != col) {
            std::swap(a[pivot], a[col]);
            std::swap(b[pivot], b[col]);
        }
        const double diag = a[col][col];
        for (std::size_t row = col + 1; row < n; ++row) {
            const double factor = a[row][col] / diag;
            if (factor == 0.0) continue;
            a[row][col] = 0.0;
            for (std::size_t j = col + 1; j < n; ++j) {
                a[row][j] -= factor * a[col][j];
            }
            b[row] -= factor * b[col];
        }
    }
    x.assign(n, 0.0);
    for (std::size_t i = n; i-- > 0;) {
        double value = b[i];
        for (std::size_t j = i + 1; j < n; ++j) value -= a[i][j] * x[j];
        x[i] = value / a[i][i];
        if (!std::isfinite(x[i])) return false;
    }
    return true;
}

// Returns log(det(A)) or -inf when singular/invalid.
inline double logdet_matrix(Matrix a) {
    const std::size_t n = a.size();
    double logdet = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (a[i].size() != n) return -INFINITY;
    }
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivot = col;
        double best = std::fabs(a[col][col]);
        for (std::size_t row = col + 1; row < n; ++row) {
            const double value = std::fabs(a[row][col]);
            if (value > best) {
                best = value;
                pivot = row;
            }
        }
        if (!(best > 1e-14) || !std::isfinite(best)) return -INFINITY;
        if (pivot != col) std::swap(a[pivot], a[col]);
        const double diag = a[col][col];
        if (diag <= 0.0) return -INFINITY;
        logdet += std::log(diag);
        for (std::size_t row = col + 1; row < n; ++row) {
            const double factor = a[row][col] / diag;
            if (factor == 0.0) continue;
            for (std::size_t j = col + 1; j < n; ++j) {
                a[row][j] -= factor * a[col][j];
            }
        }
    }
    return std::isfinite(logdet) ? logdet : -INFINITY;
}

inline bool invert_matrix(const Matrix& a, Matrix& inverse) {
    const std::size_t n = a.size();
    inverse = identity_matrix(n);
    Matrix work = a;
    for (std::size_t col = 0; col < n; ++col) {
        if (work[col].size() != n) return false;
        std::size_t pivot = col;
        double best = std::fabs(work[col][col]);
        for (std::size_t row = col + 1; row < n; ++row) {
            const double value = std::fabs(work[row][col]);
            if (value > best) {
                best = value;
                pivot = row;
            }
        }
        if (!(best > 1e-14) || !std::isfinite(best)) return false;
        if (pivot != col) {
            std::swap(work[pivot], work[col]);
            std::swap(inverse[pivot], inverse[col]);
        }
        const double diag = work[col][col];
        if (!std::isfinite(diag) || diag == 0.0) return false;
        for (std::size_t j = 0; j < n; ++j) {
            work[col][j] /= diag;
            inverse[col][j] /= diag;
        }
        for (std::size_t row = 0; row < n; ++row) {
            if (row == col) continue;
            const double factor = work[row][col];
            if (factor == 0.0) continue;
            for (std::size_t j = 0; j < n; ++j) {
                work[row][j] -= factor * work[col][j];
                inverse[row][j] -= factor * inverse[col][j];
            }
        }
    }
    for (const auto& row : inverse) {
        for (double value : row) {
            if (!std::isfinite(value)) return false;
        }
    }
    return true;
}

}  // namespace hrt::infer
