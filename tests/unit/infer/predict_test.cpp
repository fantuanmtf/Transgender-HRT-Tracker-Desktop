#include <cmath>
#include <vector>

#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/infer/predict.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/profile.h"
#include "hrt/pd/pd_forecast.h"
#include "hrt/pd/pd_times.h"
#include "hrt/pk/analyte_predictor.h"
#include "support/test.h"

using namespace hrt;

static bool near(double a, double b, double tol) {
    return std::fabs(a - b) <= tol * (1.0 + std::fabs(a) + std::fabs(b));
}

TEST(infer_predictor_matches_fixed_standard_forecast) {
    Profile profile{};
    profile.direction = Direction::feminizing;
    profile.age_years = 30;
    profile.height_mm = 1700;
    profile.weight_g = 65000;
    std::vector<DoseEvent> events{
        {1, "estradiol_oral", 2000, Instant{1767225600}},
        {2, "estradiol_oral", 2000, Instant{1767312000}},
        {3, "testosterone_cypionate_im", 200000, Instant{1767225600}}};
    const auto predictor = infer::Predictor::create(profile, events, {}, all_drugs(),
                                                   1767225600);
    ASSERT_TRUE(predictor.ok());
    const auto resolved = resolve_doses(events, all_drugs());
    ASSERT_TRUE(resolved.ok());
    const double times[] = {1767225600.0 + 3600.0, 1767268800.0, 1767398400.0};
    for (int index = 0; index < 2; ++index) {
        const Analyte analyte = index == 0 ? Analyte::estradiol : Analyte::testosterone;
        double logs[3] = {};
        ASSERT_TRUE(predictor.value().log_standard(analyte, std::log(0.8), std::log(1.2),
                                                    times, 3, logs));
        for (int i = 0; i < 3; ++i) {
            const auto fixed = predict_analyte_level(
                resolved.value(), analyte, Instant{static_cast<int64_t>(times[i])},
                Fp::from_ratio(8, 10), Fp::from_ratio(12, 10));
            ASSERT_TRUE(fixed.ok());
            const double expected = static_cast<double>(fixed.value().level.raw) /
                                    4294967296.0;
            EXPECT_TRUE(near(std::exp(logs[i]), expected, 2e-4));
        }
    }
}

TEST(infer_predictor_matches_fixed_pd_total) {
    Profile profile{};
    profile.direction = Direction::feminizing;
    profile.age_years = 25;
    profile.height_mm = 1700;
    profile.weight_g = 65000;
    std::vector<DoseEvent> events;
    uint64_t id = 1;
    const int64_t start = 1767225600;
    for (int day = 0; day < 12; ++day) {
        events.push_back({id++, "estradiol_oral", 2000, Instant{start + day * 86400}});
    }
    const double anchor = static_cast<double>(start + 10 * 86400);
    const auto predictor = infer::Predictor::create(
        profile, events, {}, all_drugs(), static_cast<int64_t>(anchor));
    ASSERT_TRUE(predictor.ok());
    const double times[] = {anchor + 43200.0, anchor + 21600.0};
    // Times must be sorted for the predictor API.
    const double sorted_times[] = {times[1], times[0]};
    double logs[2] = {};
    ASSERT_TRUE(predictor.value().log_pd_t(0.0, 0.0,
                                            std::log(1.2), std::log(0.7), true,
                                            anchor, sorted_times, 2, logs));
    PdForecastRequest request;
    request.from = Instant{static_cast<int64_t>(sorted_times[0])};
    request.to = Instant{static_cast<int64_t>(sorted_times[1])};
    request.step = Duration{21600};
    const auto fixed = build_pd_forecast(profile, events, {}, all_drugs(), request,
                                         Fp::from_ratio(12, 10), Fp::from_ratio(7, 10));
    ASSERT_TRUE(fixed.ok());
    ASSERT_EQ(fixed.value().rows.size(), static_cast<size_t>(2));
    for (size_t i = 0; i < 2; ++i) {
        const double expected =
            static_cast<double>(fixed.value().rows[i].t_total_pg_ml.raw) / 4294967296.0;
        EXPECT_TRUE(near(std::exp(logs[i]), expected, 5e-3));
    }
    ASSERT_TRUE(predictor.value().log_pd_e2(std::log(1.1), std::log(0.9), sorted_times, 2,
                                             logs));
    ASSERT_TRUE(predictor.value().log_standard(Analyte::estradiol, std::log(1.1),
                                                std::log(0.9), sorted_times, 2, logs));
}

TEST(infer_predictor_fixed_pd_canonical_grid) {
    Profile profile{};
    profile.direction = Direction::feminizing;
    profile.age_years = 25;
    profile.height_mm = 1700;
    profile.weight_g = 65000;
    std::vector<DoseEvent> events{{1, "estradiol_oral", 2000, Instant{1767225600}}};
    const auto predictor = infer::Predictor::create(
        profile, events, {}, all_drugs(), 1767225600);
    ASSERT_TRUE(predictor.ok());
    const double times[] = {1767225600.0 + 7200.0 + 123.0,
                            1767225600.0 + 7200.0 + 123.0 + 4500.0};
    double logs[2] = {};
    ASSERT_TRUE(predictor.value().log_pd_t(0.0, 0.0, std::log(1.2), std::log(0.7), true,
                                            1767225600.0, times, 2, logs));
    const std::vector<Instant> requested{Instant{static_cast<int64_t>(times[0])},
                                         Instant{static_cast<int64_t>(times[1])}};
    PdCalibrationOptions options;
    options.rho = Fp::from_ratio(12, 10);
    options.aa = Fp::from_ratio(7, 10);
    options.has_aa_start = true;
    options.aa_start = Instant{1767225600};
    const auto fixed = build_pd_rows_at_times(profile, events, {}, all_drugs(), requested,
                                              Instant{1767225600}, options);
    ASSERT_TRUE(fixed.ok());
    for (std::size_t i = 0; i < 2; ++i) {
        const double expected =
            static_cast<double>(fixed.value()[i].t_total_pg_ml.raw) / 4294967296.0;
        EXPECT_TRUE(near(std::exp(logs[i]), expected, 5e-3));
    }
}
