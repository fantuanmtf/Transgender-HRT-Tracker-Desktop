#include <cmath>
#include <cstdint>

#include "hrt/pd/binding.h"
#include "support/test.h"

namespace {

using hrt::Fp;

bool near(Fp a, Fp b, double tolerance) {
    return std::fabs(static_cast<double>(a.raw - b.raw) /
                     static_cast<double>(std::int64_t{1} << 32)) <= tolerance;
}

}  // namespace

TEST(binding_fixed_point_sqrt) {
    EXPECT_TRUE(near(hrt::fp_sqrt(Fp::from_int(9)), Fp::from_int(3), 1e-5));
    EXPECT_TRUE(near(hrt::fp_sqrt(Fp::from_int(2)), Fp::from_ratio(141421, 100000), 1e-4));
    EXPECT_TRUE(hrt::fp_sqrt(Fp::from_int(0)) == Fp::zero());
    EXPECT_TRUE(hrt::fp_sqrt(Fp::from_int(-4)) == Fp::zero());
}

TEST(binding_estradiol_mass_action_and_bioavailable) {
    const auto zero = hrt::free_bioavailable_e2(Fp::zero(), Fp::from_int(40),
                                                 Fp::from_int(43));
    EXPECT_TRUE(zero.ok());
    EXPECT_TRUE(zero.value().free_pg_ml == Fp::zero());

    const auto result = hrt::free_bioavailable_e2(
        Fp::from_int(100), Fp::from_int(40), Fp::from_int(43));
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.value().free_pg_ml > Fp::from_ratio(2400, 1000));
    EXPECT_TRUE(result.value().free_pg_ml < Fp::from_ratio(2500, 1000));
    EXPECT_TRUE(result.value().bioavailable_pg_ml > Fp::from_int(69));
    EXPECT_TRUE(result.value().bioavailable_pg_ml < Fp::from_int(70));
    EXPECT_TRUE(result.value().bioavailable_pg_ml > result.value().free_pg_ml);

    const auto no_shbg = hrt::free_bioavailable_e2(
        Fp::from_int(100), Fp::zero(), Fp::from_int(43));
    EXPECT_TRUE(no_shbg.ok());
    EXPECT_TRUE(no_shbg.value().free_pg_ml > result.value().free_pg_ml);

    const auto negative = hrt::free_bioavailable_e2(
        Fp::from_int(-1), Fp::from_int(40), Fp::from_int(43));
    EXPECT_FALSE(negative.ok());
    EXPECT_TRUE(negative.error().code == hrt::ErrorCode::invalid_argument);
}

TEST(binding_testosterone_vermeulen_quadratic) {
    const auto result = hrt::free_bioavailable_t(
        Fp::from_int(6000), Fp::from_int(40), Fp::from_ratio(430, 100));
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.value().free_pg_ml > Fp::from_int(110));
    EXPECT_TRUE(result.value().free_pg_ml < Fp::from_int(116));
    EXPECT_TRUE(result.value().bioavailable_pg_ml > Fp::from_int(2700));
    EXPECT_TRUE(result.value().bioavailable_pg_ml < Fp::from_int(2800));
    EXPECT_TRUE(result.value().bioavailable_pg_ml > result.value().free_pg_ml);

    const auto zero = hrt::free_bioavailable_t(Fp::zero(), Fp::from_int(40),
                                               Fp::from_ratio(430, 100));
    EXPECT_TRUE(zero.ok());
    EXPECT_TRUE(zero.value().free_pg_ml == Fp::zero());

    const auto huge = hrt::free_bioavailable_t(Fp::from_int(2000000000),
                                               Fp::from_int(40),
                                               Fp::from_ratio(430, 100));
    EXPECT_TRUE(huge.ok());
    EXPECT_TRUE(huge.value().free_pg_ml >= Fp::zero());
    EXPECT_TRUE(huge.value().free_pg_ml < Fp::from_int(2000000000));
}
