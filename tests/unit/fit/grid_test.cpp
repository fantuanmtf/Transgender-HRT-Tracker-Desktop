#include "hrt/fit/grid.h"
#include "support/test.h"

TEST(grid_endpoints_and_resolution) {
    const auto g = hrt::make_log2_grid(hrt::Fp::from_int(-2), hrt::Fp::from_int(2), 257).value();
    EXPECT_EQ(hrt::grid_t(g, 0).raw, hrt::Fp::from_int(-2).raw);
    EXPECT_EQ(hrt::grid_t(g, 256).raw, hrt::Fp::from_int(2).raw);
    EXPECT_EQ(g.t_step.raw, hrt::Fp::from_ratio(1, 64).raw);
    EXPECT_EQ(hrt::factor_from_log2(hrt::Fp::from_int(0)).raw, hrt::Fp::one().raw);
    const auto two = hrt::factor_from_log2(hrt::Fp::from_int(1));
    EXPECT_TRUE(two.raw > hrt::Fp::from_ratio(199, 100).raw);
    EXPECT_TRUE(two.raw < hrt::Fp::from_ratio(201, 100).raw);
    EXPECT_FALSE(hrt::make_log2_grid(hrt::Fp::from_int(1), hrt::Fp::from_int(0), 5).ok());
    EXPECT_FALSE(hrt::make_log2_grid(hrt::Fp::from_int(0), hrt::Fp::from_int(1), 1).ok());
}
