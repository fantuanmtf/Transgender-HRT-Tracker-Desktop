#include <cmath>
#include <cstdint>

#include "hrt/pd/dynamics.h"
#include "support/test.h"

namespace {

using hrt::Fp;

bool near(Fp a, Fp b, double tolerance) {
    return std::fabs(static_cast<double>(a.raw - b.raw) /
                     static_cast<double>(std::int64_t{1} << 32)) <= tolerance;
}

}  // namespace

TEST(dynamics_hpg_target_and_step) {
    EXPECT_TRUE(near(hrt::hpg_target(Fp::zero()), Fp::one(), 1e-6));
    EXPECT_TRUE(near(hrt::hpg_target(Fp::from_int(50)), Fp::from_ratio(525, 1000), 1e-6));
    EXPECT_TRUE(hrt::hpg_target(Fp::from_int(100000)) <
                hrt::hpg_target(Fp::from_int(100)));

    const Fp equilibrium = hrt::hpg_target(Fp::zero());
    EXPECT_TRUE(hrt::step_hpg(Fp::one(), Fp::zero(), 0) == Fp::one());
    const Fp one_day = hrt::step_hpg(Fp::one(), Fp::zero(), 86400);
    EXPECT_TRUE(near(one_day, sat_add(equilibrium,
                                      sat_mul(sat_sub(Fp::one(), equilibrium),
                                              hrt::fp_exp(Fp::from_int(-1)))),
                     1e-6));
    const Fp long_step = hrt::step_hpg(Fp::one(), Fp::from_int(50), 86400 * 100);
    EXPECT_TRUE(near(long_step, hrt::hpg_target(Fp::from_int(50)), 1e-5));
}

TEST(dynamics_shbg_target_and_step) {
    EXPECT_TRUE(near(hrt::shbg_target({}, Fp::zero()), Fp::from_int(40), 1e-6));

    const Fp oral_only = hrt::shbg_target({Fp::from_int(75), Fp::zero()}, Fp::zero());
    EXPECT_TRUE(near(oral_only, Fp::from_int(100), 1e-4));

    const Fp parenteral_only =
        hrt::shbg_target({Fp::zero(), Fp::from_int(500)}, Fp::zero());
    EXPECT_TRUE(near(parenteral_only, Fp::from_int(80), 1e-4));

    const Fp combined =
        hrt::shbg_target({Fp::from_int(75), Fp::from_int(500)}, Fp::zero());
    EXPECT_TRUE(near(combined, Fp::from_ratio(320, 3), 1e-3));

    const Fp t600 = hrt::shbg_target({}, Fp::from_int(6000));
    EXPECT_TRUE(near(t600, Fp::from_int(32), 1e-4));

    const Fp start = Fp::from_int(40);
    const Fp next = hrt::step_shbg(start, Fp::from_int(100), 168 * 3600);
    EXPECT_TRUE(near(next, Fp::from_int(70), 1e-3));
    EXPECT_TRUE(hrt::step_shbg(start, Fp::from_int(100), 0) == start);
}
