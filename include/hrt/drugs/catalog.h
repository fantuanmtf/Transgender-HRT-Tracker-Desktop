#pragma once

#include <array>
#include <span>
#include <string_view>

#include "hrt/drugs/transfem/estrogen/estradiol_oral.h"
#include "hrt/drugs/transfem/estrogen/estradiol_sublingual.h"
#include "hrt/drugs/transmasc/androgen/testosterone_cypionate_im.h"

namespace hrt {

inline constexpr std::array<const DrugSpec*, 3> kDrugCatalog{
    &kEstradiolOral,
    &kEstradiolSublingual,
    &kTestosteroneCypionateIm,
};

inline std::span<const DrugSpec* const> all_drugs() noexcept { return kDrugCatalog; }

inline const DrugSpec* find_drug(std::string_view id) noexcept {
    for (const DrugSpec* drug : kDrugCatalog) {
        if (drug->id == id) return drug;
    }
    return nullptr;
}

}  // namespace hrt
