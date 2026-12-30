#include "hrt/base/fp_exp.h"
#include "support/test.h"

using namespace hrt;

TEST(exp_known_points) {
    EXPECT_EQ(fp_exp(Fp::zero()), Fp::one());
    // e^1 in Q32.32 is 11674931555 raw (within 1 raw unit of 2.718281828... * 2^32).
    EXPECT_TRUE(fp_exp(Fp::one()).raw >= 11674931554 && fp_exp(Fp::one()).raw <= 11674931556);
    EXPECT_EQ(fp_exp(Fp::from_int(100)), Fp::max());
    EXPECT_EQ(fp_exp(Fp::from_int(-100)), Fp::zero());
}

TEST(exp_is_non_negative_and_monotone) {
    for (int i = -50; i <= 50; ++i) {
        const Fp a = fp_exp(Fp::from_ratio(i - 1, 4));
        const Fp b = fp_exp(Fp::from_ratio(i, 4));
        EXPECT_TRUE(a.raw >= 0 && a <= b);
    }
}
