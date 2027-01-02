#include <cstdint>
#include <limits>
#include <span>

#include "hrt/drugs/catalog.h"
#include "hrt/pk/analyte_predictor.h"
#include "support/test.h"

TEST(predictor_matches_bateman_and_scales) {
    const auto catalog = hrt::all_drugs();
    const hrt::DoseEvent dose{1, "testosterone_cypionate_im", 200000, hrt::Instant{1000}};
    const auto resolved = hrt::resolve_doses(std::span<const hrt::DoseEvent>(&dose, 1),
                                             catalog).value();
    const auto base = hrt::predict_analyte_level(resolved, hrt::Analyte::testosterone,
                                                 hrt::Instant{1000 + 48 * 3600}).value();
    const auto scaled = hrt::predict_analyte_level(resolved, hrt::Analyte::testosterone,
                                                   hrt::Instant{1000 + 48 * 3600},
                                                   hrt::Fp::from_int(2)).value();
    EXPECT_EQ(scaled.level.raw, hrt::sat_add(base.level, base.level).raw);
    const auto estradiol = hrt::predict_analyte_level(resolved, hrt::Analyte::estradiol,
                                                      hrt::Instant{1000 + 48 * 3600}).value();
    EXPECT_EQ(estradiol.level.raw, hrt::Fp::zero().raw);
    EXPECT_FALSE(estradiol.saturated);
    EXPECT_EQ(hrt::predict_analyte_level(resolved, hrt::Analyte::testosterone,
                                         hrt::Instant{1000}, hrt::Fp::zero()).error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::predict_analyte_level(resolved, hrt::Analyte::testosterone,
                                         hrt::Instant{1000}, hrt::Fp::one(), hrt::Fp::zero())
                  .error().code,
              hrt::ErrorCode::invalid_argument);
}

TEST(predictor_saturates_large_dose) {
    const auto catalog = hrt::all_drugs();
    const hrt::DoseEvent dose{1, "testosterone_cypionate_im",
                              std::numeric_limits<std::int64_t>::max(), hrt::Instant{0}};
    const auto resolved = hrt::resolve_doses(std::span<const hrt::DoseEvent>(&dose, 1),
                                             catalog).value();
    const auto level = hrt::predict_analyte_level(resolved, hrt::Analyte::testosterone,
                                                  hrt::Instant{48 * 3600}).value();
    EXPECT_TRUE(level.saturated);
    EXPECT_EQ(level.level.raw, hrt::Fp::max().raw);
}

TEST(resolve_doses_preserves_errors) {
    const auto catalog = hrt::all_drugs();
    const hrt::DoseEvent bad{1, "missing", 1, hrt::Instant{0}};
    EXPECT_EQ(hrt::resolve_doses(std::span<const hrt::DoseEvent>(&bad, 1), catalog)
                  .error().code,
              hrt::ErrorCode::not_found);
}
