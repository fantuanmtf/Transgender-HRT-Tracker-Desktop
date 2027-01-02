#include <span>
#include <vector>

#include "hrt/app/lab_overlay.h"
#include "hrt/base/pgml.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/lab_result.h"
#include "hrt/pk/analyte_predictor.h"
#include "support/test.h"

TEST(overlay_filters_sorts_and_predicts_exact_time) {
    const auto catalog = hrt::all_drugs();
    const std::vector<hrt::DoseEvent> doses{
        {1, "estradiol_oral", 2000, hrt::Instant{1767225600}}};
    const std::vector<hrt::LabResult> labs{
        {1, hrt::Analyte::estradiol, 10000, "pg/mL", hrt::Instant{1767225600}},
        {2, hrt::Analyte::testosterone, 550000, "pg/mL", hrt::Instant{1767225600}},
        {3, hrt::Analyte::estradiol, 12000, "pg/mL", hrt::Instant{1767225600}},
        {4, hrt::Analyte::prolactin, 1200, "ng/mL", hrt::Instant{1767225600}},
        {5, hrt::Analyte::estradiol, 13000, "pg/mL", hrt::Instant{1767312000}}};
    const auto rows = hrt::build_lab_overlay(doses, catalog, labs, hrt::Instant{1767225600},
                                             hrt::Instant{1767225600 + 4 * 3600}).value();
    ASSERT_EQ(rows.size(), 3U);
    EXPECT_EQ(rows[0].lab_id, 1U);
    EXPECT_EQ(rows[1].lab_id, 2U);
    EXPECT_EQ(rows[2].lab_id, 3U);
    EXPECT_EQ(rows[1].analyte, hrt::Analyte::testosterone);
    EXPECT_EQ(rows[0].measured.hundredths, 10000);
    const auto resolved = hrt::resolve_doses(doses, catalog).value();
    const auto expected = hrt::predict_analyte_level(
        resolved, hrt::Analyte::estradiol, hrt::Instant{1767225600}).value();
    EXPECT_EQ(rows[0].prior_model.hundredths,
              hrt::pgml_from_fp(expected.level, expected.saturated).hundredths);
}

TEST(overlay_rejects_bad_range) {
    const std::span<const hrt::DoseEvent> no_doses{};
    const std::span<const hrt::LabResult> no_labs{};
    EXPECT_FALSE(hrt::build_lab_overlay(no_doses, hrt::all_drugs(), no_labs,
                                        hrt::Instant{10}, hrt::Instant{5}).ok());
}
