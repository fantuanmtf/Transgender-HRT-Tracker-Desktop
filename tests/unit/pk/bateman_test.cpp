#include "hrt/base/time.h"
#include "hrt/pk/bateman.h"
#include "hrt/pk/params.h"
#include "support/test.h"

using namespace hrt;

static BatemanParams synthetic() {
    return BatemanParams{Fp::one(), Fp::from_int(10), Fp::from_ratio(1, 3600),
                         Fp::from_ratio(1, 3600), 0};  // ka == ke, V = 10 L
}

TEST(bateman_rejects_invalid_inputs) {
    auto p = synthetic();
    p.bioavailability = Fp::zero();
    EXPECT_FALSE(validate_bateman_params(p).ok());
    p = synthetic();
    EXPECT_FALSE(bateman_level(p, -1, 10).ok());
    p.ka_per_second = Fp::zero();
    EXPECT_FALSE(bateman_level(p, 1000, 10).ok());
    p = synthetic();
    p.bioavailability = Fp::from_int(2);
    EXPECT_FALSE(validate_bateman_params(p).ok());
    p = synthetic();
    p.volume_l = Fp::zero();
    EXPECT_FALSE(validate_bateman_params(p).ok());
    p = synthetic();
    p.ke_per_second = Fp::zero();
    EXPECT_FALSE(validate_bateman_params(p).ok());
    p = synthetic();
    p.lag_seconds = -1;
    EXPECT_FALSE(validate_bateman_params(p).ok());
}

TEST(bateman_zero_at_dose_and_before_lag) {
    auto p = synthetic();
    p.lag_seconds = 600;
    EXPECT_EQ(bateman_level(p, 1000, 0).value(), Fp::zero());
    EXPECT_EQ(bateman_level(p, 1000, 600).value(), Fp::zero());
    EXPECT_TRUE(bateman_level(p, 0, 3600).value() == Fp::zero());
}

TEST(bateman_equal_rates_limit_formula) {
    // base = 1 * 1000 ug * 1000 / 10 L = 100000 pg/mL; factor = 1 * e^-1.
    const Fp level = bateman_level(synthetic(), 1000, 3600).value();
    EXPECT_TRUE(level > Fp::from_int(36787) && level < Fp::from_int(36789));
}

TEST(bateman_negative_rounding_is_zero_and_large_dose_saturates) {
    auto p = synthetic();
    p.ka_per_second = Fp::from_ratio(4, 3600);
    p.ke_per_second = Fp::from_ratio(1, 3600);
    for (std::int64_t t = 1; t < 200000; t += 997) {
        const auto c = bateman_level(p, 1000, t).value();
        EXPECT_TRUE(c.raw >= 0);
    }
    EXPECT_EQ(bateman_level(p, 10000000000LL, 3600).value(), Fp::max());  // 10 g huge dose saturates
}

TEST(bateman_non_equal_rates_peak_and_decay_below_display_precision) {
    auto p = synthetic();
    p.ka_per_second = Fp::from_ratio(4, 3600);
    p.ke_per_second = Fp::from_ratio(1, 3600);
    const Fp early = bateman_level(p, 1000, 3600).value();
    EXPECT_TRUE(early > Fp::zero());
    const Fp late = bateman_level(p, 1000, 80000).value();
    EXPECT_TRUE(late > Fp::zero());
    EXPECT_TRUE(late < Fp::from_ratio(1, 100));  // below 0.01 pg/mL
}

TEST(bateman_far_future_tiny_rate_is_stable_and_non_negative) {
    auto p = synthetic();
    p.ka_per_second = Fp::from_ratio(1, 1000000);
    p.ke_per_second = Fp::from_ratio(1, 1000000000);
    const Fp level = bateman_level(p, 1000, kMaxInstantSeconds).value();
    EXPECT_TRUE(level.raw >= 0);
}

TEST(bateman_coarse_full_time_sweep_is_non_negative) {
    auto p = synthetic();
    p.ka_per_second = Fp::from_ratio(4, 3600);
    p.ke_per_second = Fp::from_ratio(1, 3600);
    for (std::int64_t t = 0; t <= kMaxInstantSeconds; t += 1000000000LL) {
        const Fp c = bateman_level(p, 1000, t).value();
        EXPECT_TRUE(c.raw >= 0);
    }
    const Fp last = bateman_level(p, 1000, kMaxInstantSeconds).value();
    EXPECT_TRUE(last.raw >= 0);
}
