#include <cmath>
#include <vector>

#include "hrt/infer/full_bayes.h"
#include "support/test.h"

using namespace hrt::infer;

namespace {
constexpr double kHour = 3600.0;

InferenceProblem make_problem(const std::vector<double>& times,
                              bool latents, double true_s, double true_k,
                              double true_rho = 1.0, double true_aa = 1.0) {
    InferenceProblem problem;
    problem.times = times;
    problem.cluster_count = count_clusters(times);
    problem.log_predict = [latents](const double* theta, std::size_t len,
                                    const double* sample_times, std::size_t count,
                                    double* out) {
        const std::size_t expected = latents ? 4 : 2;
        if (len != expected) return false;
        for (std::size_t i = 0; i < count; ++i) {
            const double hours = sample_times[i] / kHour;
            double value = theta[0] + std::log(100.0) -
                           0.05 * std::exp(theta[1]) * hours;
            if (latents) {
                value += 1.0 * theta[2] * std::sin(hours / 30.0) +
                         1.2 * theta[3] * std::cos(hours / 40.0);
            }
            out[i] = value;
        }
        return true;
    };
    for (double t : times) {
        double truth = std::log(true_s) + std::log(100.0) -
                       0.05 * true_k * (t / kHour);
        if (latents) {
            const double hours = t / kHour;
            truth += 1.0 * std::log(true_rho) * std::sin(hours / 30.0) +
                     1.2 * std::log(true_aa) * std::cos(hours / 40.0);
        }
        problem.obs_values.push_back(std::exp(truth));
        problem.log_obs.push_back(truth);
    }
    return problem;
}
}  // namespace

TEST(full_bayes_refuses_sparse_data_and_reports_weights) {
    const auto sparse = evaluate_full_bayes(
        make_problem({0, 24 * kHour}, false, 1.0, 1.0), FullBayesOptions{});
    EXPECT_FALSE(sparse.accepted);
    EXPECT_TRUE(sparse.refusal_reason.find("3 usable labs") != std::string::npos);

    const std::vector<double> times = {0, 24 * kHour, 48 * kHour, 72 * kHour,
                                       96 * kHour, 120 * kHour};
    const auto outcome = evaluate_full_bayes(
        make_problem(times, false, 1.25, 0.85), FullBayesOptions{});
    ASSERT_TRUE(outcome.accepted);
    ASSERT_EQ(outcome.hypothesis_weights.size(), std::size_t{7});
    double sum = 0.0;
    for (const auto& entry : outcome.hypothesis_weights) sum += entry.second;
    EXPECT_TRUE(std::abs(sum - 1.0) < 1e-6);
    ASSERT_EQ(outcome.factors.size(), std::size_t{2});
    EXPECT_EQ(outcome.factors[0].name, "s");
    EXPECT_EQ(outcome.factors[1].name, "k");
    EXPECT_TRUE(std::abs(outcome.factors[0].estimate_log - std::log(1.25)) < 0.35);
    EXPECT_TRUE(std::abs(outcome.factors[1].estimate_log - std::log(0.85)) < 0.30);
    EXPECT_TRUE(outcome.has_reference);
    EXPECT_TRUE(outcome.log_correction != nullptr);
    EXPECT_TRUE(outcome.time_varying);
}

TEST(full_bayes_pd_latents_layout_and_caveats) {
    const std::vector<double> times = {0, 24 * kHour, 48 * kHour, 72 * kHour,
                                       96 * kHour, 120 * kHour};
    FullBayesOptions options;
    options.pd_model = true;
    options.fit_rho = true;
    options.fit_aa = true;
    const auto outcome = evaluate_full_bayes(
        make_problem(times, true, 1.1, 0.9, 1.2, 0.6), options);
    ASSERT_TRUE(outcome.accepted);
    ASSERT_EQ(outcome.factors.size(), std::size_t{4});
    EXPECT_EQ(outcome.factors[2].name, "rho");
    EXPECT_EQ(outcome.factors[3].name, "aa");
    bool has_caveat = false;
    for (const auto& note : outcome.notes) {
        if (note.find("not a diagnosis") != std::string::npos ||
            note.find("non-causal") != std::string::npos) {
            has_caveat = true;
        }
    }
    EXPECT_TRUE(has_caveat);
}
