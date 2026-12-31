#include "hrt/base/fp.h"
#include "support/test.h"

using namespace hrt;

static_assert(Fp::one().raw == (std::int64_t{1} << 32));

TEST(fp_saturates_instead_of_wrapping) {
    EXPECT_EQ(sat_add(Fp::max(), Fp::one()), Fp::max());
    EXPECT_EQ(sat_sub(Fp::min(), Fp::one()), Fp::min());
    EXPECT_EQ(sat_mul(Fp::max(), Fp::from_int(2)), Fp::max());
    EXPECT_EQ(sat_neg(Fp::min()), Fp::max());
}

TEST(fp_ratio_rounds_and_saturates) {
    EXPECT_EQ(Fp::from_ratio(1, 2).raw, std::int64_t{1} << 31);
    EXPECT_EQ(Fp::from_ratio(1, 0), Fp::max());
    EXPECT_EQ(Fp::from_ratio(-1, 0), Fp::min());
}

TEST(fp_mul_int_scales_without_pre_saturating_seconds) {
    EXPECT_EQ(sat_mul_int(Fp::from_ratio(1, 2), 1000), Fp::from_int(500));
    // raw 1 is 2^-32; times 10^12 seconds is about 232.83, still far below Fp::max().
    const Fp big_seconds = sat_mul_int(Fp::from_raw(1), 1000000000000LL);
    EXPECT_TRUE(big_seconds > Fp::from_int(232) && big_seconds < Fp::from_int(233));
}
