#include <cmath>
#include <vector>

#include "hrt/infer/mipd.h"
#include "support/test.h"

using namespace hrt::infer;

namespace {

constexpr double kHour = 3600.0;

InferenceProblem make_problem(const std::vector<double>& times,
                              double true_s, double true_k,
                              double noise = 0.0) {
    InferenceProblem problem;
    problem.times = times;
    problem.cluster_count = count_clusters(times);
    problem.log_predict = [](const double* theta, std::size_t len,
                             const double* sample_times, std::size_t count,
                             double* out) {
        if (len != 2) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const double hours = sample_times[i] / kHour;
            const double k = std::exp(theta[1]);
            out[i] = theta[0] + std::log(100.0) - 0.05 * k * hours;
        }
        return true;
    };
    for (std::size_t i = 0; i < times.size(); ++i) {
        const double hours = times[i] / kHour;
        const double truth = std::log(true_s) + std::log(100.0) -
                             0.05 * true_k * hours + noise * (i % 2 == 0 ? 0.1 : -0.1);
        problem.obs_values.push_back(std::exp(truth));
        problem.log_obs.push_back(truth);
    }
    return problem;
}

}  // namespace

TEST(mipd_refuses_sparse_data) {
    const auto outcome = evaluate_hybrid_mipd(make_problem({0, 24 * kHour}, 1.0, 1.0));
    EXPECT_FALSE(outcome.accepted);
    EXPECT_TRUE(outcome.refusal_reason.find("3 usable labs") != std::string::npos);
}

TEST(mipd_recovers_synthetic_factors_deterministically) {
    const std::vector<double> times = {0, 12 * kHour, 24 * kHour, 48 * kHour,
                                       72 * kHour, 96 * kHour, 120 * kHour,
                                       144 * kHour};
    const auto problem = make_problem(times, 1.3, 0.8);
    const auto first = evaluate_hybrid_mipd(problem);
    const auto second = evaluate_hybrid_mipd(problem);
    ASSERT_TRUE(first.accepted);
    ASSERT_EQ(first.factors.size(), std::size_t{2});
    EXPECT_EQ(first.factors[0].name, "s");
    EXPECT_EQ(first.factors[1].name, "k");
    EXPECT_TRUE(std::abs(first.factors[0].estimate_log - std::log(1.3)) < 0.25);
    EXPECT_TRUE(std::abs(first.factors[1].estimate_log - std::log(0.8)) < 0.20);
    EXPECT_EQ(first.factors[0].estimate_log, second.factors[0].estimate_log);
    EXPECT_EQ(first.factors[1].estimate_log, second.factors[1].estimate_log);
    EXPECT_TRUE(first.factors[0].low_log <= first.factors[0].estimate_log);
    EXPECT_TRUE(first.factors[0].estimate_log <= first.factors[0].high_log);
}
