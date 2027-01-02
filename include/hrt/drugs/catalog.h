#pragma once

#include <array>
#include <span>
#include <string_view>

#include "hrt/drugs/catalog_tracked.h"
#include "hrt/drugs/transfem/estrogen/estradiol_oral.h"
#include "hrt/drugs/transfem/estrogen/estradiol_sublingual.h"
#include "hrt/drugs/transmasc/androgen/testosterone_cypionate_im.h"

namespace hrt {

inline constexpr std::array<const DrugSpec*, 28> kDrugCatalog{
    &kEstradiolOral,           &kEstradiolSublingual,
    &kTestosteroneCypionateIm, &kEstradiolGel006,
    &kEstradiolPatch,          &kEstradiolValerateIm,
    &kEstradiolCypionateIm,    &kEstradiolEnanthateIm,
    &kEstradiolUndecylateIm,   &kSpironolactoneOral,
    &kCyproteroneAcetateOral,  &kBicalutamideOral,
    &kLeuprolideDepot,         &kGoserelinDepot,
    &kTriptorelinDepot,        &kProgesteroneOral,
    &kDydrogesteroneOral,      &kTestosteroneCypionateSc,
    &kTestosteroneEnanthateIm, &kTestosteroneEnanthateSc,
    &kTestosteroneUndecanoateIm, &kTestosteroneGel1Pct,
    &kTestosteroneGel1p62Pct,  &kTestosteroneGel2Pct,
    &kTestosteronePatch,       &kTestosteronePellets,
    &kFinasterideOral,         &kDutasterideOral,
};

inline std::span<const DrugSpec* const> all_drugs() noexcept { return kDrugCatalog; }

inline const DrugSpec* find_drug(std::string_view id) noexcept {
    for (const DrugSpec* drug : kDrugCatalog) {
        if (drug->id == id) return drug;
    }
    return nullptr;
}

}  // namespace hrt
