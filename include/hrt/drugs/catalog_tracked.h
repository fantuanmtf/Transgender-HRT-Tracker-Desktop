#pragma once

#include "hrt/drugs/common/drug_spec.h"

namespace hrt {

// Tracked-only catalog entries for 0.0.5. They record canonical dose amounts
// but do not predict concentrations or effects. Evidence docs live under docs/pk/.

inline constexpr std::string_view kTrackedOnlyReason =
    "Tracked-only in 0.0.5: no defensible concentration or effect model is implemented "
    "for this formulation.";
inline constexpr std::string_view kTrackedOnlySafety =
    "Tracked only; no concentration or hormone-effect curve is predicted. Follow your "
    "prescriber's guidance.";

inline constexpr DrugSpec kEstradiolGel006{
    "estradiol_gel_006", "Estradiol gel 0.06%", Direction::feminizing, "estrogen",
    Route::transdermal, Analyte::estradiol, 0, std::nullopt,
    "docs/pk/estradiol_gel_006.md", kTrackedOnlyReason, kTrackedOnlySafety,
    DoseUnit::gel_grams, 600};

inline constexpr DrugSpec kEstradiolPatch{
    "estradiol_patch", "Estradiol patch", Direction::feminizing, "estrogen",
    Route::transdermal, Analyte::estradiol, 0, std::nullopt,
    "docs/pk/estradiol_patch.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kEstradiolValerateIm{
    "estradiol_valerate_im", "Estradiol valerate (IM)", Direction::feminizing, "estrogen",
    Route::intramuscular, Analyte::estradiol, 0, std::nullopt,
    "docs/pk/estradiol_valerate_im.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kEstradiolCypionateIm{
    "estradiol_cypionate_im", "Estradiol cypionate (IM)", Direction::feminizing, "estrogen",
    Route::intramuscular, Analyte::estradiol, 0, std::nullopt,
    "docs/pk/estradiol_cypionate_im.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kEstradiolEnanthateIm{
    "estradiol_enanthate_im", "Estradiol enanthate (IM)", Direction::feminizing, "estrogen",
    Route::intramuscular, Analyte::estradiol, 0, std::nullopt,
    "docs/pk/estradiol_enanthate_im.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kEstradiolUndecylateIm{
    "estradiol_undecylate_im", "Estradiol undecylate (IM)", Direction::feminizing, "estrogen",
    Route::intramuscular, Analyte::estradiol, 0, std::nullopt,
    "docs/pk/estradiol_undecylate_im.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kSpironolactoneOral{
    "spironolactone_oral", "Spironolactone (oral)", Direction::feminizing, "antiandrogen",
    Route::oral, std::nullopt, 0, std::nullopt, "docs/pk/spironolactone_oral.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kCyproteroneAcetateOral{
    "cyproterone_acetate_oral", "Cyproterone acetate (oral)", Direction::feminizing,
    "antiandrogen", Route::oral, std::nullopt, 0, std::nullopt,
    "docs/pk/cyproterone_acetate_oral.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kBicalutamideOral{
    "bicalutamide_oral", "Bicalutamide (oral)", Direction::feminizing, "antiandrogen",
    Route::oral, std::nullopt, 0, std::nullopt, "docs/pk/bicalutamide_oral.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kLeuprolideDepot{
    "leuprolide_depot", "Leuprolide depot", Direction::feminizing, "antiandrogen",
    Route::intramuscular, std::nullopt, 0, std::nullopt, "docs/pk/leuprolide_depot.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kGoserelinDepot{
    "goserelin_depot", "Goserelin depot", Direction::feminizing, "antiandrogen",
    Route::subcutaneous, std::nullopt, 0, std::nullopt, "docs/pk/goserelin_depot.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTriptorelinDepot{
    "triptorelin_depot", "Triptorelin depot", Direction::feminizing, "antiandrogen",
    Route::intramuscular, std::nullopt, 0, std::nullopt, "docs/pk/triptorelin_depot.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kProgesteroneOral{
    "progesterone_oral", "Micronized progesterone (oral)", Direction::feminizing,
    "progestogen", Route::oral, std::nullopt, 0, std::nullopt,
    "docs/pk/progesterone_oral.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kDydrogesteroneOral{
    "dydrogesterone_oral", "Dydrogesterone (oral)", Direction::feminizing, "progestogen",
    Route::oral, std::nullopt, 0, std::nullopt, "docs/pk/dydrogesterone_oral.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTestosteroneCypionateSc{
    "testosterone_cypionate_sc", "Testosterone cypionate (SC)", Direction::masculinizing,
    "androgen", Route::subcutaneous, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_cypionate_sc.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTestosteroneEnanthateIm{
    "testosterone_enanthate_im", "Testosterone enanthate (IM)", Direction::masculinizing,
    "androgen", Route::intramuscular, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_enanthate_im.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTestosteroneEnanthateSc{
    "testosterone_enanthate_sc", "Testosterone enanthate (SC)", Direction::masculinizing,
    "androgen", Route::subcutaneous, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_enanthate_sc.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTestosteroneUndecanoateIm{
    "testosterone_undecanoate_im", "Testosterone undecanoate (IM)", Direction::masculinizing,
    "androgen", Route::intramuscular, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_undecanoate_im.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTestosteroneGel1Pct{
    "testosterone_gel_1pct", "Testosterone gel 1%", Direction::masculinizing, "androgen",
    Route::transdermal, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_gel_1pct.md", kTrackedOnlyReason, kTrackedOnlySafety,
    DoseUnit::gel_grams, 10000};

inline constexpr DrugSpec kTestosteroneGel1p62Pct{
    "testosterone_gel_1p62pct", "Testosterone gel 1.62%", Direction::masculinizing,
    "androgen", Route::transdermal, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_gel_1p62pct.md", kTrackedOnlyReason, kTrackedOnlySafety,
    DoseUnit::gel_grams, 16200};

inline constexpr DrugSpec kTestosteroneGel2Pct{
    "testosterone_gel_2pct", "Testosterone gel 2%", Direction::masculinizing, "androgen",
    Route::transdermal, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_gel_2pct.md", kTrackedOnlyReason, kTrackedOnlySafety,
    DoseUnit::gel_grams, 20000};

inline constexpr DrugSpec kTestosteronePatch{
    "testosterone_patch", "Testosterone patch", Direction::masculinizing, "androgen",
    Route::transdermal, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_patch.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kTestosteronePellets{
    "testosterone_pellets", "Testosterone pellets", Direction::masculinizing, "androgen",
    Route::subcutaneous, Analyte::testosterone, 0, std::nullopt,
    "docs/pk/testosterone_pellets.md", kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kFinasterideOral{
    "finasteride_oral", "Finasteride (oral)", Direction::masculinizing, "adjunct",
    Route::oral, std::nullopt, 0, std::nullopt, "docs/pk/finasteride_oral.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

inline constexpr DrugSpec kDutasterideOral{
    "dutasteride_oral", "Dutasteride (oral)", Direction::masculinizing, "adjunct",
    Route::oral, std::nullopt, 0, std::nullopt, "docs/pk/dutasteride_oral.md",
    kTrackedOnlyReason, kTrackedOnlySafety};

}  // namespace hrt
