#include <array>
#include <span>

#include "hrt/fit/posterior.h"
#include "support/test.h"

TEST(posterior_symmetric_quantiles) {
    const std::array<hrt::Fp, 3> ts{hrt::Fp::from_int(-1), hrt::Fp::from_int(0),
                                    hrt::Fp::from_int(1)};
    const std::array<hrt::Fp, 3> weights{hrt::Fp::one(), hrt::Fp::from_int(2), hrt::Fp::one()};
    const auto summary = hrt::summarize_factor_posterior(
        ts, weights, 1, hrt::Fp::from_int(-1), hrt::Fp::from_int(1),
        hrt::Fp::from_ratio(1, 100)).value();
    EXPECT_EQ(summary.estimate_t.raw, hrt::Fp::from_int(0).raw);
    EXPECT_EQ(summary.low_t.raw, hrt::Fp::from_int(-1).raw);
    EXPECT_EQ(summary.high_t.raw, hrt::Fp::from_int(1).raw);
    EXPECT_TRUE(summary.bound_contact);
}

TEST(posterior_interior_interval_has_no_bound_contact) {
    const std::array<hrt::Fp, 5> ts = {hrt::Fp::from_int(-2), hrt::Fp::from_int(-1),
                                       hrt::Fp::from_int(0), hrt::Fp::from_int(1),
                                       hrt::Fp::from_int(2)};
    const std::array<hrt::Fp, 5> weights = {hrt::Fp::from_ratio(1, 100),
                                            hrt::Fp::from_ratio(1, 10), hrt::Fp::one(),
                                            hrt::Fp::from_ratio(1, 10),
                                            hrt::Fp::from_ratio(1, 100)};
    const auto summary = hrt::summarize_factor_posterior(
                             ts, weights, 2, hrt::Fp::from_int(-2), hrt::Fp::from_int(2),
                             hrt::Fp::from_ratio(1, 100))
                             .value();
    EXPECT_FALSE(summary.bound_contact);
}

TEST(posterior_marks_bound_contact_and_rejects_bad_input) {
    const std::array<hrt::Fp, 3> ts{hrt::Fp::from_int(-1), hrt::Fp::from_int(0),
                                    hrt::Fp::from_int(1)};
    const std::array<hrt::Fp, 3> weights{hrt::Fp::one(), hrt::Fp::zero(), hrt::Fp::zero()};
    const auto summary = hrt::summarize_factor_posterior(
        ts, weights, 0, hrt::Fp::from_int(-1), hrt::Fp::from_int(1),
        hrt::Fp::from_int(1)).value();
    EXPECT_TRUE(summary.bound_contact);
    EXPECT_EQ(summary.low_t.raw, hrt::Fp::from_int(-1).raw);
    EXPECT_EQ(summary.high_t.raw, hrt::Fp::from_int(-1).raw);

    const std::array<hrt::Fp, 2> short_weights{hrt::Fp::one(), hrt::Fp::one()};
    EXPECT_FALSE(hrt::summarize_factor_posterior(ts, short_weights, 0, hrt::Fp::from_int(-1),
                                                 hrt::Fp::from_int(1), hrt::Fp::one())
                     .ok());
    EXPECT_FALSE(hrt::summarize_factor_posterior(ts, weights, 3, hrt::Fp::from_int(-1),
                                                 hrt::Fp::from_int(1), hrt::Fp::one())
                     .ok());
    EXPECT_FALSE(hrt::summarize_factor_posterior(
                     std::span<const hrt::Fp>(), std::span<const hrt::Fp>(), 0,
                     hrt::Fp::from_int(-1), hrt::Fp::from_int(1), hrt::Fp::one())
                     .ok());
    const std::array<hrt::Fp, 3> zero_weights{hrt::Fp::zero(), hrt::Fp::zero(), hrt::Fp::zero()};
    EXPECT_FALSE(hrt::summarize_factor_posterior(ts, zero_weights, 0, hrt::Fp::from_int(-1),
                                                 hrt::Fp::from_int(1), hrt::Fp::one())
                     .ok());
}
