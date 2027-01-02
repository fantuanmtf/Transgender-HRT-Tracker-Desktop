#include <cmath>
#include <cstdint>
#include <vector>

#include "hrt/drugs/catalog.h"
#include "hrt/pd/pd_forecast.h"
#include "support/test.h"

namespace {

using hrt::Analyte;
using hrt::Direction;
using hrt::DoseEvent;
using hrt::Fp;
using hrt::Gonadectomy;
using hrt::Instant;
using hrt::LabResult;
using hrt::PdForecastRequest;
using hrt::Profile;

bool near(Fp a, Fp b, double tolerance) {
    return std::fabs(static_cast<double>(a.raw - b.raw) /
                     static_cast<double>(std::int64_t{1} << 32)) <= tolerance;
}

Instant at(std::int64_t seconds) { return Instant{seconds}; }

Profile profile_15() {
    return Profile{Direction::feminizing, 15, 1700, 65000, Gonadectomy::none, 0};
}

}  // namespace

TEST(pd_forecast_no_doses_uses_age_baseline_and_default_binding) {
    const Profile profile = profile_15();
    const auto baseline = hrt::age_testosterone_baseline(15);
    PdForecastRequest request{at(1000), at(1000), hrt::Duration{3600}, 100};
    const auto result = hrt::build_pd_forecast(profile, {}, {}, hrt::all_drugs(), request);
    ASSERT_TRUE(result.ok());
    const auto& outcome = result.value();
    EXPECT_EQ(outcome.rows.size(), std::size_t{1});
    EXPECT_TRUE(!outcome.age_extrapolated);
    EXPECT_TRUE(!outcome.baseline_from_profile);
    EXPECT_TRUE(near(outcome.rows[0].shbg_nmol_l, Fp::from_int(40), 1e-6));
    EXPECT_TRUE(near(outcome.rows[0].t_total_pg_ml, baseline.testosterone_pg_ml, 1e-4));
    EXPECT_TRUE(outcome.rows[0].e2_free_pg_ml == Fp::zero());
    EXPECT_TRUE(outcome.rows[0].e2_bio_pg_ml == Fp::zero());
    EXPECT_TRUE(outcome.rows[0].t_free_pg_ml > Fp::zero());
    EXPECT_TRUE(outcome.rows[0].t_bio_pg_ml > outcome.rows[0].t_free_pg_ml);
}

TEST(pd_forecast_profile_override_gonadectomy_and_age_extrapolation) {
    Profile young = profile_15();
    young.age_years = 5;
    PdForecastRequest request{at(1000), at(1000), hrt::Duration{3600}, 100};
    const auto young_result =
        hrt::build_pd_forecast(young, {}, {}, hrt::all_drugs(), request);
    ASSERT_TRUE(young_result.ok());
    EXPECT_TRUE(young_result.value().age_extrapolated);
    EXPECT_TRUE(near(young_result.value().rows[0].t_total_pg_ml,
                     Fp::from_ratio(213416, 1000), 1e-3));

    Profile override_profile = profile_15();
    override_profile.baseline_testosterone_pg_ml = 500000;  // 5000.00 pg/mL
    const auto override_result =
        hrt::build_pd_forecast(override_profile, {}, {}, hrt::all_drugs(), request);
    ASSERT_TRUE(override_result.ok());
    EXPECT_TRUE(override_result.value().baseline_from_profile);
    EXPECT_TRUE(!override_result.value().age_extrapolated);
    EXPECT_TRUE(near(override_result.value().rows[0].t_total_pg_ml,
                     Fp::from_int(5000), 1e-3));

    Profile post_op = override_profile;
    post_op.gonadectomy = Gonadectomy::gonadectomy;
    const auto post_op_result =
        hrt::build_pd_forecast(post_op, {}, {}, hrt::all_drugs(), request);
    ASSERT_TRUE(post_op_result.ok());
    EXPECT_TRUE(near(post_op_result.value().rows[0].t_total_pg_ml,
                     Fp::from_int(200), 1e-3));
}

TEST(pd_forecast_dynamic_shbg_hpg_and_estradiol_binding) {
    const Instant origin = at(1767225600);  // 2026-01-01T00:00:00Z
    const Instant dose_at = at(origin.seconds - 10 * 24 * 3600);
    std::vector<DoseEvent> doses;
    std::uint64_t id = 1;
    for (std::int64_t offset = -10 * 24 * 3600; offset <= -12 * 3600; offset += 12 * 3600) {
        doses.push_back(DoseEvent{id++, "estradiol_oral", 2000,
                                  at(origin.seconds + offset)});
    }
    (void)dose_at;
    const Profile profile = profile_15();
    const auto result = hrt::build_pd_forecast(
        profile, doses, {}, hrt::all_drugs(),
        PdForecastRequest{origin, at(origin.seconds + 24 * 3600),
                          hrt::Duration{12 * 3600}, 100});
    ASSERT_TRUE(result.ok());
    const auto& rows = result.value().rows;
    EXPECT_EQ(rows.size(), std::size_t{3});
    EXPECT_TRUE(rows[0].shbg_nmol_l > Fp::from_int(40));
    EXPECT_TRUE(rows[2].shbg_nmol_l > rows[0].shbg_nmol_l);
    EXPECT_TRUE(rows[0].e2_free_pg_ml > Fp::zero());
    EXPECT_TRUE(rows[0].e2_bio_pg_ml > rows[0].e2_free_pg_ml);
    const auto baseline = hrt::age_testosterone_baseline(15);
    EXPECT_TRUE(rows[0].t_total_pg_ml < baseline.testosterone_pg_ml);
    EXPECT_TRUE(rows[2].t_total_pg_ml < baseline.testosterone_pg_ml);
}

TEST(pd_forecast_latest_shbg_and_albumin_labs_override_binding) {
    const Instant t = at(1767225600);
    std::vector<LabResult> labs{
        LabResult{1, Analyte::shbg, 6000, "nmol/L", at(t.seconds - 100)},
        LabResult{2, Analyte::shbg, 3000, "nmol/L", at(t.seconds - 50)},
        LabResult{3, Analyte::albumin, 430, "g/dL", at(t.seconds)},
        LabResult{4, Analyte::albumin, 500, "g/dL", at(t.seconds + 1)},
    };
    Profile profile = profile_15();
    profile.gonadectomy = Gonadectomy::gonadectomy;
    const auto result = hrt::build_pd_forecast(
        profile, {}, labs, hrt::all_drugs(),
        PdForecastRequest{t, t, hrt::Duration{3600}, 100});
    ASSERT_TRUE(result.ok());
    const auto& row = result.value().rows[0];
    EXPECT_TRUE(near(row.t_total_pg_ml, Fp::from_int(200), 1e-3));
    const auto t_binding = hrt::free_bioavailable_t(
        row.t_total_pg_ml, Fp::from_int(30), Fp::from_ratio(43, 10));
    ASSERT_TRUE(t_binding.ok());
    EXPECT_TRUE(row.t_free_pg_ml == t_binding.value().free_pg_ml);
    EXPECT_TRUE(row.t_bio_pg_ml == t_binding.value().bioavailable_pg_ml);
    EXPECT_TRUE(near(row.shbg_nmol_l, Fp::from_int(40), 1e-6));
}

TEST(pd_forecast_rejects_bad_requests_and_parameters) {
    const Profile profile = profile_15();
    const auto bad_range = hrt::build_pd_forecast(
        profile, {}, {}, hrt::all_drugs(),
        PdForecastRequest{at(2000), at(1000), hrt::Duration{3600}, 100});
    ASSERT_TRUE(!bad_range.ok());
    EXPECT_TRUE(bad_range.error().code == hrt::ErrorCode::invalid_argument);
    const auto bad_rows = hrt::build_pd_forecast(
        profile, {}, {}, hrt::all_drugs(),
        PdForecastRequest{at(1000), at(1000), hrt::Duration{3600}, 0});
    ASSERT_TRUE(!bad_rows.ok());
    const auto bad_rho = hrt::build_pd_forecast(
        profile, {}, {}, hrt::all_drugs(),
        PdForecastRequest{at(1000), at(1000), hrt::Duration{3600}, 100},
        Fp::zero());
    ASSERT_TRUE(!bad_rho.ok());
    std::vector<DoseEvent> unknown{
        DoseEvent{1, "unknown_drug", 2000, at(900)},
    };
    const auto bad_drug = hrt::build_pd_forecast(
        profile, unknown, {}, hrt::all_drugs(),
        PdForecastRequest{at(1000), at(1000), hrt::Duration{3600}, 100});
    ASSERT_TRUE(!bad_drug.ok());
    EXPECT_TRUE(bad_drug.error().code == hrt::ErrorCode::not_found);
}
