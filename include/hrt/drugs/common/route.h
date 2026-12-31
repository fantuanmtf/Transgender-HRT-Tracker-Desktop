#pragma once

#include <string_view>

namespace hrt {

enum class Route { oral, sublingual, intramuscular, subcutaneous, transdermal };

inline std::string_view to_string(Route route) noexcept {
    switch (route) {
        case Route::oral: return "oral";
        case Route::sublingual: return "sublingual";
        case Route::intramuscular: return "intramuscular";
        case Route::subcutaneous: return "subcutaneous";
        case Route::transdermal: return "transdermal";
    }
    return "unknown";
}

}  // namespace hrt
