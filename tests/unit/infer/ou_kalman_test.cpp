#include <cmath>
#include <vector>

#include "hrt/infer/ou_kalman.h"
#include "support/test.h"

using namespace hrt::infer;

namespace {
constexpr double kHour = 3600.0;

InferenceProblem make_flat_problem(const std::vector<double>& times,
                                   const std::vector<double>& obs) {
    InferenceProblem problem;
    problem.times = times;
    problem.cluster_count = count_clusters(times);
    problem.log_predict = [](const double* theta, std::size_t len,
                             const double* sample_times, std::size_t count,
                             double* out) {
        if (len != 2) return false;
        for (std::size_t i = 0; i < count; ++i) {
            (void)sample_times[i];
            out[i] = std::log(100.0) + theta[0];
        }
        return true;
    };
    for (double value : obs) {
        problem.obs_values.push_back(value);
        problem.log_obs.push_back(std::log(value));
    }
    return problem;
}
}  // namespace

TEST(ou_kalman_refuses_single_lab) {
    const auto outcome = evaluate_ou_kalman(make_flat_problem({0}, {100.0}));
    EXPECT_FALSE(outcome.accepted);
    EXPECT_TRUE(outcome.refusal_reason.find("2 usable labs") != std::string::npos);
}

TEST(ou_kalman_posterior_continuous_and_decays) {
    const std::vector<double> times = {0, 24 * kHour, 48 * kHour, 72 * kHour};
    const std::vector<double> obs = {150.0, 140.0, 135.0, 130.0};
    const auto problem = make_flat_problem(times, obs);
    const auto first = evaluate_ou_kalman(problem);
    const auto second = evaluate_ou_kalman(problem);
    ASSERT_TRUE(first.accepted);
    EXPECT_TRUE(first.time_varying);
    EXPECT_TRUE(first.has_reference);
    EXPECT_TRUE(first.log_correction != nullptr);
    ASSERT_FALSE(first.notes.empty());
    EXPECT_TRUE(first.notes[0].find("retrospective OU") != std::string::npos);
    const double at_last = first.log_correction(72 * kHour);
    EXPECT_TRUE(std::abs(at_last - first.reference_log_factor) < 1e-9);
    EXPECT_TRUE(first.reference_low_log <= first.reference_log_factor);
    EXPECT_TRUE(first.reference_log_factor <= first.reference_high_log);
    // Continuous before/just after first lab and decays toward zero far away.
    const double before_a = first.log_correction(-kHour);
    const double before_b = first.log_correction(-kHour - 1.0);
    EXPECT_TRUE(std::abs(before_a - before_b) < 1e-4);
    EXPECT_TRUE(std::abs(first.log_correction(2000 * kHour)) <
                std::abs(first.log_correction(72 * kHour)));
    EXPECT_EQ(first.log_correction(72 * kHour), second.log_correction(72 * kHour));
    EXPECT_EQ(first.reference_low_log, second.reference_low_log);
}
