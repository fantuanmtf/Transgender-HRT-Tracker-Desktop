#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/route.h"
#include "hrt/model/profile.h"
#include "hrt/pk/params.h"

namespace hrt {

enum class DoseUnit { milligrams, gel_grams };

struct DrugSpec {
    std::string_view id;
    std::string_view display_name;
    Direction group;              // transfem -> feminizing, transmasc -> masculinizing
    std::string_view class_name;  // "estrogen", "androgen", ...
    Route route;
    std::optional<Analyte> analyte;
    std::uint32_t hold_minutes;   // 0 when not applicable
    std::optional<BatemanParams> params;
    std::string_view evidence_doc;  // repo-relative docs/pk/... path
    std::string_view tracked_reason{};
    std::string_view safety_note{};
    DoseUnit dose_unit{DoseUnit::milligrams};
    std::int64_t ug_per_gel_gram{0};
};

inline bool has_forecast(const DrugSpec& spec) noexcept { return spec.params.has_value(); }
inline bool is_gel_dose(const DrugSpec& spec) noexcept {
    return spec.dose_unit == DoseUnit::gel_grams;
}

}  // namespace hrt
