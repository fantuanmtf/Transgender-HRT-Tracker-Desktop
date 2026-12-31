#include <cmath>
#include <limits>
#include <vector>

#include "hrt/infer/constants.h"
#include "hrt/infer/field.h"
#include "hrt/infer/matrix.h"
#include "hrt/infer/optimize.h"
#include "hrt/infer/stats.h"
#include "hrt/infer/types.h"
#include "support/test.h"

using namespace hrt::infer;

static bool near(double a, double b, double tol = 1e-6) {
    return std::fabs(a - b) <= tol * (1.0 + std::fabs(a) + std::fabs(b));
}

TEST(infer_constants_and_bounds) {
    EXPECT_TRUE(near(kZ90, 1.6448536269514722, 1e-12));
    EXPECT_TRUE(near(kLogSMax, std::log(4.0), 1e-12));
    EXPECT_TRUE(near(kLogKMin, -std::log(2.0), 1e-12));
    EXPECT_TRUE(near(kLogRangeS, std::log(16.0), 1e-12));
    EXPECT_TRUE(near(clamp_factor(std::log(100.0)), 100.0, 1e-12));
    EXPECT_TRUE(near(clamp_factor(kLogFactorMax + 10.0), 100.0, 1e-12));
    EXPECT_TRUE(near(clamp_factor(kLogFactorMin - 10.0), 0.01, 1e-12));
    EXPECT_TRUE(touches_bound(-std::log(4.0) + 0.0005, kLogSMin, kLogSMax,
                              kBoundTouchTolerance));
    EXPECT_FALSE(touches_bound(0.0, kLogSMin, kLogSMax, kBoundTouchTolerance));
    std::vector<double> times{0.0, 6.0 * 3600.0, 12.0 * 3600.0 + 1.0};
    EXPECT_EQ(count_clusters(times), static_cast<std::size_t>(2));
}

TEST(infer_matrix_and_stats) {
    Matrix a{{2.0, 1.0}, {1.0, 3.0}};
    Vector b{1.0, 2.0};
    Vector x;
    EXPECT_TRUE(solve_linear(a, b, x));
    EXPECT_TRUE(near(x[0], 0.2));
    EXPECT_TRUE(near(x[1], 0.6));
    Matrix inv;
    EXPECT_TRUE(invert_matrix(a, inv));
    EXPECT_TRUE(near(inv[0][0], 0.6));
    EXPECT_TRUE(near(inv[1][1], 0.4));
    const double ld = logdet_matrix(a);
    EXPECT_TRUE(std::isfinite(ld));
    EXPECT_TRUE(near(ld, std::log(5.0)));
    EXPECT_TRUE(near(normal_cdf(0.0), 0.5));
    EXPECT_TRUE(near(normal_cdf(1.96), 0.975, 1e-3));
    std::vector<double> means{0.0, 2.0};
    std::vector<double> sds{1.0, 0.5};
    std::vector<double> weights{0.5, 0.5};
    double q = mixture_quantile(weights, means, sds, 0.5);
    EXPECT_TRUE(q > 0.0 && q < 2.0);
    EXPECT_TRUE(near(mixture_cdf(weights, means, sds, q), 0.5, 1e-6));
    EXPECT_TRUE(near(logsumexp({0.0, 0.0}), std::log(2.0)));
    // SPD matrix that requires pivoting in naive elimination.
    Matrix spd{{1.0, 2.0}, {2.0, 5.0}};
    EXPECT_TRUE(near(logdet_matrix(spd), 0.0, 1e-12));
    Matrix singular{{1.0, 2.0}, {2.0, 4.0}};
    EXPECT_TRUE(std::isinf(logdet_matrix(singular)) && logdet_matrix(singular) < 0.0);
    Matrix indefinite{{1.0, 2.0}, {2.0, 1.0}};
    EXPECT_TRUE(std::isinf(logdet_matrix(indefinite)) && logdet_matrix(indefinite) < 0.0);
}

TEST(infer_optimize_and_field) {
    auto objective = [](const Vector& v) {
        return (v[0] - 1.5) * (v[0] - 1.5) + 2.0 * (v[1] + 0.5) * (v[1] + 0.5);
    };
    const Vector lows{-3.0, -3.0};
    const Vector highs{3.0, 3.0};
    auto result = minimize_bfgs(objective, Vector{0.0, 0.0}, lows, highs);
    EXPECT_TRUE(result.ok);
    EXPECT_TRUE(near(result.x[0], 1.5, 1e-4));
    EXPECT_TRUE(near(result.x[1], -0.5, 1e-4));
    const Matrix hess = numeric_hessian(objective, result.x, lows, highs);
    EXPECT_TRUE(near(hess[0][0], 2.0, 1e-3));
    EXPECT_TRUE(near(hess[1][1], 4.0, 1e-3));
    auto bounded = [&](const Vector& v) {
        if (v[0] < lows[0] || v[1] < lows[1] || v[0] > highs[0] || v[1] > highs[1]) {
            return std::numeric_limits<double>::infinity();
        }
        return 0.5 * v[0] * v[0] + 0.5 * v[1] * v[1] + v[0] * v[1];
    };
    const Matrix bound_hess = numeric_hessian(bounded, {-3.0, -3.0}, lows, highs, 1e-2);
    EXPECT_TRUE(near(bound_hess[0][0], 1.0, 1e-3));
    EXPECT_TRUE(near(bound_hess[1][1], 1.0, 1e-3));
    EXPECT_TRUE(std::isfinite(bound_hess[0][1]));
    EXPECT_TRUE(near(bound_hess[0][1], 1.0, 1e-3));
    auto bad = [](const Vector&) { return std::numeric_limits<double>::quiet_NaN(); };
    const Matrix bad_hess = numeric_hessian(bad, {0.0, 0.0}, {-1.0, -1.0}, {1.0, 1.0}, 1e-2);
    EXPECT_TRUE(std::isnan(bad_hess[0][0]));

    std::vector<double> sample_times{0.0, 3600.0};
    ClearanceField field(
        [](double k, double t) { return std::log(k) + 0.001 * t; }, sample_times);
    const double mid = field.interpolate(std::log(1.0), 1);
    EXPECT_TRUE(near(mid, 3.6, 1e-3));
    const double low = field.interpolate(std::log(0.5), 0);
    const double high = field.interpolate(std::log(2.0), 0);
    EXPECT_TRUE(low < high);
}
