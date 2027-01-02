#include <cmath>
#include <vector>

#include "hrt/infer/ekf.h"
#include "support/test.h"

using namespace hrt::infer;

namespace {
constexpr double kHour = 3600.0;

InferenceProblem make_problem(const std::vector<double>& times,
                              double true_s, double true_k) {
    InferenceProblem problem;
    problem.times = times;
    problem.cluster_count = count_clusters(times);
    problem.log_predict = [](const double* theta, std::size_t len,
                             const double* sample_times, std::size_t count,
                             double* out) {
        if (len != 2) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const double hours = sample_times[i] / kHour;
            out[i] = theta[0] + std::log(100.0) -
                     0.05 * std::exp(theta[1]) * hours;
        }
        return true;
    };
    for (double t : times) {
        const double truth = std::log(true_s) + std::log(100.0) -
                             0.05 * true_k * (t / kHour);
        problem.obs_values.push_back(std::exp(truth));
        problem.log_obs.push_back(truth);
    }
    return problem;
}
}  // namespace

TEST(ekf_refuses_sparse_data) {
    const auto outcome = evaluate_ekf(make_problem({0, 12 * kHour}, 1.0, 1.0));
    EXPECT_FALSE(outcome.accepted);
    EXPECT_TRUE(outcome.refusal_reason.find("3 usable labs") != std::string::npos);
}

TEST(ekf_filters_synthetic_factors) {
    const std::vector<double> times = {0, 24 * kHour, 48 * kHour, 72 * kHour,
                                       96 * kHour, 120 * kHour};
    const auto problem = make_problem(times, 1.2, 0.85);
    const auto first = evaluate_ekf(problem);
    const auto second = evaluate_ekf(problem);
    ASSERT_TRUE(first.accepted);
    ASSERT_EQ(first.factors.size(), std::size_t{2});
    EXPECT_EQ(first.factors[0].name, "s");
    EXPECT_EQ(first.factors[1].name, "k");
    EXPECT_TRUE(std::abs(first.factors[0].estimate_log - std::log(1.2)) < 0.35);
    EXPECT_TRUE(std::abs(first.factors[1].estimate_log - std::log(0.85)) < 0.35);
    EXPECT_EQ(first.factors[0].estimate_log, second.factors[0].estimate_log);
    EXPECT_EQ(first.factors[1].estimate_log, second.factors[1].estimate_log);
    EXPECT_FALSE(first.notes.empty());
    EXPECT_TRUE(first.notes[0].find("causal") != std::string::npos);
}
