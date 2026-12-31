#include "render/text_format.h"

#include <cstdint>

namespace hrt::cli {
namespace {

std::uint64_t pow10(std::uint32_t digits) {
    std::uint64_t value = 1;
    for (std::uint32_t i = 0; i < digits; ++i) value *= 10;
    return value;
}

std::string format_scaled(std::uint64_t scaled, std::uint32_t digits, bool trim_fraction) {
    const std::uint64_t divisor = pow10(digits);
    const std::uint64_t whole = scaled / divisor;
    std::uint64_t fraction = scaled % divisor;
    std::string result = std::to_string(whole);
    if (digits == 0) return result;
    std::string frac = std::to_string(fraction);
    if (frac.size() < digits) frac.insert(0, digits - frac.size(), '0');
    if (trim_fraction) {
        while (!frac.empty() && frac.back() == '0') frac.pop_back();
        if (frac.empty()) return result;
    }
    return result + "." + frac;
}

}  // namespace

std::string format_mg_from_ug(std::int64_t ug) {
    if (ug <= 0) return "0";
    return format_scaled(static_cast<std::uint64_t>(ug), 3, true);
}

std::string format_cm_from_mm(std::uint32_t mm) {
    return format_scaled(mm, 1, false);
}

std::string format_kg_from_g(std::uint32_t grams) {
    return format_scaled(grams, 3, false);
}

}  // namespace hrt::cli
