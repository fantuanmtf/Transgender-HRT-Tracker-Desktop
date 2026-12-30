#pragma once

#include <cstdint>
#include <string>

namespace hrt::cli {

std::string format_mg_from_ug(std::int64_t ug);
std::string format_cm_from_mm(std::uint32_t mm);
std::string format_kg_from_g(std::uint32_t grams);

}  // namespace hrt::cli
