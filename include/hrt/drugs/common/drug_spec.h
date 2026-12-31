#pragma once

#include <cstdint>
#include <string_view>

#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/route.h"
#include "hrt/model/profile.h"
#include "hrt/pk/params.h"

namespace hrt {

struct DrugSpec {
    std::string_view id;
    std::string_view display_name;
    Direction group;              // transfem -> feminizing, transmasc -> masculinizing
    std::string_view class_name;  // "estrogen", "androgen", ...
    Route route;
    Analyte analyte;
    std::uint32_t hold_minutes;   // 0 when not applicable
    BatemanParams params;
    std::string_view evidence_doc;  // repo-relative docs/pk/... path
    bool has_forecast;              // true for all three 0.0.1 entries
};

}  // namespace hrt
