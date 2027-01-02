#include <cmath>
#include <cstdint>

#include "hrt/pd/age_baseline.h"
#include "support/test.h"

namespace {

using hrt::Fp;

bool near(Fp a, Fp b, double tolerance) {
    return std::fabs(static_cast<double>(a.raw - b.raw) /
                     static_cast<double>(std::int64_t{1} << 32)) <= tolerance;
}

}  // namespace

TEST(age_baseline_midpoints_clamps_and_interpolation) {
    const auto young = hrt::age_testosterone_baseline(6);
    EXPECT_TRUE(young.age_extrapolated);
    EXPECT_TRUE(near(young.testosterone_pg_ml, Fp::from_ratio(213416, 1000), 1e-6));

    const auto age7 = hrt::age_testosterone_baseline(7);
    EXPECT_FALSE(age7.age_extrapolated);
    EXPECT_TRUE(near(age7.testosterone_pg_ml, Fp::from_ratio(209090, 1000), 1e-6));

    const auto age10 = hrt::age_testosterone_baseline(10);
    EXPECT_FALSE(age10.age_extrapolated);
    EXPECT_TRUE(near(age10.testosterone_pg_ml, Fp::from_ratio(511910, 1000), 1e-6));

    const auto age14 = hrt::age_testosterone_baseline(14);
    EXPECT_FALSE(age14.age_extrapolated);
    const Fp expected14 = sat_add(
        Fp::from_ratio(2315852, 1000),
        sat_mul(sat_sub(Fp::from_ratio(3881864, 1000), Fp::from_ratio(2315852, 1000)),
                Fp::from_ratio(3, 4)));
    EXPECT_TRUE(near(age14.testosterone_pg_ml, expected14, 1e-6));

    const auto adult = hrt::age_testosterone_baseline(30);
    EXPECT_TRUE(adult.age_extrapolated);
    EXPECT_TRUE(near(adult.testosterone_pg_ml, Fp::from_ratio(4816280, 1000), 1e-6));

    EXPECT_TRUE(hrt::kGonadectomyTestosteroneFloorPgMl == Fp::from_int(200));
}
