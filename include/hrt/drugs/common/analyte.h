#pragma once

#include <string_view>

namespace hrt {

enum class Analyte { estradiol, testosterone };

inline std::string_view to_string(Analyte analyte) noexcept {
    switch (analyte) {
        case Analyte::estradiol: return "estradiol";
        case Analyte::testosterone: return "testosterone";
    }
    return "unknown";
}

}  // namespace hrt
