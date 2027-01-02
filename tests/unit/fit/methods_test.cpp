#include "hrt/drugs/catalog.h"
#include "hrt/fit/exposure.h"
#include "hrt/fit/exposure_ke.h"
#include "hrt/fit/registry.h"
#include "support/test.h"

TEST(registry_lists_both_methods_without_aliases) {
    EXPECT_EQ(hrt::calibration_methods().size(), 2U);
    const auto* a = hrt::find_calibration_method("exposure");
    const auto* b = hrt::find_calibration_method("exposure-ke");
    ASSERT_TRUE(a != nullptr);
    ASSERT_TRUE(b != nullptr);
    EXPECT_EQ(a->factors.size(), 1U);
    EXPECT_EQ(b->factors.size(), 2U);
    EXPECT_EQ(a->factors[0].grid_points, 257U);
    EXPECT_EQ(b->factors[0].grid_points, 257U);
    EXPECT_EQ(b->factors[1].grid_points, 65U);
    EXPECT_TRUE(hrt::find_calibration_method("auto") == nullptr);
    EXPECT_TRUE(hrt::find_calibration_method(hrt::CalibrationMethod::exposure_ke) == b);
    EXPECT_EQ(hrt::to_string(hrt::CalibrationMethod::exposure_ke), "exposure-ke");
}

TEST(evaluators_report_no_valid_grid_for_zero_predictions) {
    const auto catalog = hrt::all_drugs();
    const hrt::DoseEvent dose{1, "estradiol_oral", 2000, hrt::Instant{1000}};
    const auto resolved = hrt::resolve_doses(
        std::span<const hrt::DoseEvent>(&dose, 1), catalog).value();
    const hrt::CalibrationObservation obs{hrt::Instant{0}, hrt::Fp::from_int(100)};
    const hrt::CalibrationInput input{
        resolved, hrt::Analyte::estradiol,
        std::span<const hrt::CalibrationObservation>(&obs, 1)};
    const auto out = hrt::evaluate_exposure(
        *hrt::find_calibration_method("exposure"), input).value();
    EXPECT_FALSE(out.has_valid_grid);
    EXPECT_TRUE(out.factors.empty());

    const auto out2 = hrt::evaluate_exposure_ke(
        *hrt::find_calibration_method("exposure-ke"), input).value();
    EXPECT_FALSE(out2.has_valid_grid);
    EXPECT_TRUE(out2.factors.empty());
}
