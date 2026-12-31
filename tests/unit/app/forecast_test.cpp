#include <array>
#include <vector>

#include "hrt/app/forecast.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/dose_event.h"
#include "support/test.h"

using namespace hrt;

TEST(forecast_empty_is_zero) {
    const ForecastRequest req{Instant{1767225600}, Instant{1767225600 + 2 * 3600},
                              Duration{3600}, 10000};
    const auto rows = build_forecast({}, all_drugs(), req).value();
    EXPECT_EQ(rows.size(), 3U);
    EXPECT_EQ(rows[0].levels.size(), 2U);
    EXPECT_EQ(rows[1].at.seconds, 1767225600 + 3600);
    EXPECT_EQ(rows[2].levels[0].value, PgMl::zero());
    EXPECT_EQ(rows[2].levels[1].value, PgMl::zero());
    EXPECT_EQ(rows[2].levels[0].analyte, Analyte::estradiol);
    EXPECT_EQ(rows[2].levels[1].analyte, Analyte::testosterone);
}

TEST(forecast_uses_large_stored_dose_without_clamp) {
    DrugSpec spec{};
    spec.id = "test_no_ceiling";
    spec.display_name = "test";
    spec.group = Direction::feminizing;
    spec.class_name = "test";
    spec.route = Route::oral;
    spec.analyte = Analyte::estradiol;
    spec.hold_minutes = 0;
    spec.params = BatemanParams{Fp::one(), Fp::from_int(1000000000),
                                Fp::from_ratio(1, 3600), Fp::from_ratio(1, 3600), 0};
    spec.evidence_doc = "test";
    spec.has_forecast = true;
    const std::array<const DrugSpec*, 1> catalog{&spec};
    const Instant t0{1767225600};
    const DoseEvent small{1, "test_no_ceiling", 10000000000LL, t0};  // old oral ceiling
    const DoseEvent large{2, "test_no_ceiling", 20000000000LL, t0};  // twice old ceiling
    const DoseEvent original = large;
    const ForecastRequest req{t0, t0 + 3600, Duration{3600}, 10};
    const auto one = build_forecast({small}, catalog, req).value();
    const auto two = build_forecast({large}, catalog, req).value();
    EXPECT_EQ(large, original);
    EXPECT_FALSE(one[1].levels[0].value.capped);
    EXPECT_FALSE(two[1].levels[0].value.capped);
    EXPECT_TRUE(two[1].levels[0].value.hundredths > one[1].levels[0].value.hundredths);
}

TEST(forecast_rejects_bad_requests_and_unknown_drugs) {
    DoseEvent ev{1, "unknown_drug", 1000, Instant{1767225600}};
    const ForecastRequest good{Instant{1767225600}, Instant{1767225600 + 1}, Duration{1}, 10};
    EXPECT_EQ(build_forecast({ev}, all_drugs(), good).error().code, ErrorCode::not_found);
    EXPECT_FALSE(build_forecast({}, all_drugs(),
                                ForecastRequest{Instant{5}, Instant{4}, Duration{1}, 10})
                     .ok());
    EXPECT_FALSE(build_forecast({}, all_drugs(),
                                ForecastRequest{Instant{0}, Instant{100}, Duration{0}, 10})
                     .ok());
    EXPECT_FALSE(build_forecast({}, all_drugs(),
                                ForecastRequest{Instant{0}, Instant{100}, Duration{1}, 10})
                     .ok());
    EXPECT_FALSE(build_forecast({}, all_drugs(),
                                ForecastRequest{Instant{0}, Instant{0}, Duration{1}, 0})
                     .ok());
    // Invalid events are rejected even when their time is after the forecast window.
    DoseEvent late_bad{1, "unknown_drug", 1000, Instant{1767225600 + 100}};
    const ForecastRequest early{Instant{1767225600}, Instant{1767225600 + 10}, Duration{1}, 20};
    EXPECT_EQ(build_forecast({late_bad}, all_drugs(), early).error().code,
              ErrorCode::not_found);
}

TEST(forecast_superposition_and_numeric_saturation) {
    const Instant t0{1767225600};
    const DoseEvent a{1, "testosterone_cypionate_im", 100000, t0};
    const DoseEvent b{2, "testosterone_cypionate_im", 100000, t0 + 3600};
    const ForecastRequest req{t0, t0 + 24 * 3600, Duration{6 * 3600}, 100};
    const auto both = build_forecast({a, b}, all_drugs(), req).value();
    const auto only_a = build_forecast({a}, all_drugs(), req).value();
    const auto only_b = build_forecast({b}, all_drugs(), req).value();
    for (std::size_t i = 1; i < both.size(); ++i) {
        if (only_a[i].levels[1].value.capped || only_b[i].levels[1].value.capped) continue;
        const std::int64_t expected =
            only_a[i].levels[1].value.hundredths + only_b[i].levels[1].value.hundredths;
        const std::int64_t diff = expected - both[i].levels[1].value.hundredths;
        EXPECT_TRUE(diff >= -1 && diff <= 1);
    }

    DrugSpec sat_spec{};
    sat_spec.id = "test_saturating";
    sat_spec.display_name = "test";
    sat_spec.group = Direction::feminizing;
    sat_spec.class_name = "test";
    sat_spec.route = Route::oral;
    sat_spec.analyte = Analyte::estradiol;
    sat_spec.hold_minutes = 0;
    sat_spec.params = BatemanParams{Fp::one(), Fp::from_int(1), Fp::from_ratio(1, 3600),
                                    Fp::from_ratio(1, 3600), 0};
    sat_spec.evidence_doc = "test";
    sat_spec.has_forecast = true;
    const std::array<const DrugSpec*, 1> sat_catalog{&sat_spec};
    const DoseEvent sat_dose{1, "test_saturating", 1000000000LL, t0};
    const auto sat = build_forecast({sat_dose}, sat_catalog,
                                    ForecastRequest{t0, t0 + 3600, Duration{3600}, 10})
                         .value();
    EXPECT_EQ(sat[1].levels[0].value, PgMl::saturated());
    EXPECT_TRUE(sat[1].levels[0].value.capped);
}

TEST(forecast_inclusive_row_limit_is_accepted) {
    const Instant t0{1767225600};
    const ForecastRequest exact{t0, t0 + 9, Duration{1}, 10};
    const auto rows = build_forecast({}, all_drugs(), exact);
    EXPECT_TRUE(rows.ok());
    EXPECT_EQ(rows.value().size(), 10U);
}
