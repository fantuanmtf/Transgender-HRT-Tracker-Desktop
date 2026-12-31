#include <filesystem>
#include <string>

#include "hrt/base/pgml.h"
#include "hrt/drugs/catalog.h"
#include "hrt/drugs/common/gel_dose.h"
#include "hrt/pk/bateman.h"
#include "support/test.h"

using namespace hrt;

TEST(catalog_has_unique_descriptors_covering_roadmap) {
    const auto drugs = all_drugs();
    EXPECT_EQ(drugs.size(), 28U);
    for (const char* id : {"estradiol_oral", "estradiol_sublingual", "estradiol_gel_006",
                           "estradiol_patch", "estradiol_valerate_im", "estradiol_cypionate_im",
                           "estradiol_enanthate_im", "estradiol_undecylate_im",
                           "spironolactone_oral", "cyproterone_acetate_oral", "bicalutamide_oral",
                           "leuprolide_depot", "goserelin_depot", "triptorelin_depot",
                           "progesterone_oral", "dydrogesterone_oral", "testosterone_cypionate_im",
                           "testosterone_cypionate_sc", "testosterone_enanthate_im",
                           "testosterone_enanthate_sc", "testosterone_undecanoate_im",
                           "testosterone_gel_1pct", "testosterone_gel_1p62pct",
                           "testosterone_gel_2pct", "testosterone_patch", "testosterone_pellets",
                           "finasteride_oral", "dutasteride_oral"}) {
        EXPECT_TRUE(find_drug(id) != nullptr);
    }
    EXPECT_TRUE(find_drug("does_not_exist") == nullptr);
    for (std::size_t i = 0; i < drugs.size(); ++i) {
        EXPECT_TRUE(drugs[i]->evidence_doc.starts_with("docs/pk/"));
        EXPECT_TRUE(drugs[i]->evidence_doc.ends_with(".md"));
        EXPECT_TRUE(std::filesystem::exists(
            std::filesystem::path(HRT_SOURCE_DIR) / std::string(drugs[i]->evidence_doc)));
        EXPECT_FALSE(drugs[i]->safety_note.empty());
        if (!has_forecast(*drugs[i])) {
            EXPECT_FALSE(drugs[i]->tracked_reason.empty());
        }
        for (std::size_t j = i + 1; j < drugs.size(); ++j) {
            EXPECT_TRUE(drugs[i]->id != drugs[j]->id);
        }
    }
}

TEST(catalog_metadata_and_params) {
    const DrugSpec* oral = find_drug("estradiol_oral");
    const DrugSpec* sub = find_drug("estradiol_sublingual");
    EXPECT_EQ(oral->hold_minutes, 0U);
    EXPECT_EQ(sub->hold_minutes, 60U);
    EXPECT_TRUE(oral->analyte == Analyte::estradiol);
    EXPECT_TRUE(sub->analyte == Analyte::estradiol);
    EXPECT_EQ(oral->route, Route::oral);
    EXPECT_EQ(sub->route, Route::sublingual);
    EXPECT_EQ(oral->group, Direction::feminizing);
    EXPECT_EQ(sub->group, Direction::feminizing);
    EXPECT_EQ(oral->class_name, "estrogen");
    EXPECT_EQ(sub->class_name, "estrogen");
    const DrugSpec* t = find_drug("testosterone_cypionate_im");
    EXPECT_TRUE(t->analyte == Analyte::testosterone);
    EXPECT_EQ(t->route, Route::intramuscular);
    EXPECT_EQ(t->group, Direction::masculinizing);
    EXPECT_EQ(t->class_name, "androgen");
    EXPECT_EQ(t->hold_minutes, 0U);
    for (const DrugSpec* d : all_drugs()) {
        EXPECT_FALSE(d->safety_note.empty());
        if (has_forecast(*d)) {
            EXPECT_TRUE(validate_bateman_params(*d->params).ok());
        } else {
            EXPECT_FALSE(d->tracked_reason.empty());
        }
        EXPECT_TRUE(d->evidence_doc.starts_with("docs/pk/"));
    }
    EXPECT_EQ(to_string(Analyte::estradiol), "estradiol");
    EXPECT_EQ(to_string(Analyte::testosterone), "testosterone");
    EXPECT_EQ(to_string(Route::oral), "oral");
    EXPECT_EQ(to_string(Route::sublingual), "sublingual");
    EXPECT_EQ(to_string(Route::intramuscular), "intramuscular");
}

TEST(catalog_exact_evidence_parameters) {
    const DrugSpec* oral = find_drug("estradiol_oral");
    EXPECT_EQ(oral->evidence_doc, "docs/pk/estradiol_oral.md");
    EXPECT_EQ(oral->params->bioavailability, Fp::from_ratio(49, 1000));
    EXPECT_EQ(oral->params->volume_l,
              Fp::from_ratio(727283153453544LL, 1000000000000LL));
    EXPECT_EQ(oral->params->ka_per_second,
              Fp::from_ratio(50317010961294LL, 1000000000000000000LL));
    EXPECT_EQ(oral->params->ke_per_second,
              Fp::from_ratio(45479974433603LL, 2000000000000000000LL));
    EXPECT_EQ(oral->params->lag_seconds, 0);

    const DrugSpec* sub = find_drug("estradiol_sublingual");
    EXPECT_EQ(sub->evidence_doc, "docs/pk/estradiol_sublingual.md");
    EXPECT_EQ(sub->params->bioavailability, Fp::one());
    EXPECT_EQ(sub->params->volume_l,
              Fp::from_ratio(522696709842706LL, 100000000000LL));
    EXPECT_EQ(sub->params->ka_per_second,
              Fp::from_ratio(675185535578736LL, 1000000000000000000LL));
    EXPECT_EQ(sub->params->ke_per_second,
              Fp::from_ratio(394598297552122LL, 5000000000000000000LL));
    EXPECT_EQ(sub->params->lag_seconds, 0);

    const DrugSpec* t = find_drug("testosterone_cypionate_im");
    EXPECT_EQ(t->evidence_doc, "docs/pk/testosterone_cypionate_im.md");
    EXPECT_EQ(t->params->bioavailability, Fp::one());
    EXPECT_EQ(t->params->volume_l, Fp::from_int(14400));
    EXPECT_EQ(t->params->ka_per_second, Fp::from_ratio(61, 4320000));
    EXPECT_EQ(t->params->ke_per_second, Fp::from_ratio(13, 6220800));
    EXPECT_EQ(t->params->lag_seconds, 0);
}

TEST(catalog_declared_reference_peaks_render_as_documented) {
    const DrugSpec* oral = find_drug("estradiol_oral");
    const Fp oral_peak = bateman_level(oral->params.value(), 1000, 8 * 3600).value();
    EXPECT_EQ(format_pg_ml(pgml_from_fp(oral_peak, false)), "35.00 pg/mL");

    const DrugSpec* sub = find_drug("estradiol_sublingual");
    const Fp sub_peak = bateman_level(sub->params.value(), 1000, 3600).value();
    EXPECT_EQ(format_pg_ml(pgml_from_fp(sub_peak, false)), "144.00 pg/mL");
}

TEST(catalog_gel_dose_conversions_are_exact) {
    const DrugSpec* e2 = find_drug("estradiol_gel_006");
    EXPECT_TRUE(is_gel_dose(*e2));
    EXPECT_EQ(e2->ug_per_gel_gram, 600);
    const auto one = gel_dose_ug_from_grams(*e2, "1.25");
    EXPECT_TRUE(one.ok());
    EXPECT_EQ(one.value(), 750);
    const auto two = gel_dose_ug_from_grams(*e2, "2.5");
    EXPECT_TRUE(two.ok());
    EXPECT_EQ(two.value(), 1500);
    EXPECT_EQ(gel_dose_ug_from_grams(*e2, "0.001").error().code,
              ErrorCode::invalid_argument);
    EXPECT_EQ(gel_dose_ug_from_grams(*e2, "0").error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(gel_dose_ug_from_grams(*find_drug("estradiol_oral"), "1").error().code,
              ErrorCode::invalid_argument);
    EXPECT_EQ(gel_dose_ug_from_grams(*find_drug("testosterone_gel_1pct"), "1").value(),
              10000);
    EXPECT_EQ(gel_dose_ug_from_grams(*find_drug("testosterone_gel_1p62pct"), "1").value(),
              16200);
    EXPECT_EQ(gel_dose_ug_from_grams(*find_drug("testosterone_gel_2pct"), "1").value(),
              20000);
}

TEST(catalog_testosterone_reference_peak) {
    const DrugSpec* t = find_drug("testosterone_cypionate_im");
    // Evidence doc target: 200 mg peaks near 1.84 days at about 9966 pg/mL;
    // 44 h is checked within ±1% so the test records the peak magnitude, not rounding.
    const PgMl peak = pgml_from_fp(bateman_level(t->params.value(), 200000, 44 * 3600).value(), false);
    EXPECT_TRUE(peak.hundredths >= 986634 && peak.hundredths <= 1006566);
    EXPECT_FALSE(peak.capped);
}
