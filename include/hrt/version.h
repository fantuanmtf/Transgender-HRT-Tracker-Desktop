#pragma once

#include <string_view>

namespace hrt {

inline constexpr std::string_view kVersion = "0.0.5";
inline constexpr std::string_view version_string() noexcept { return kVersion; }

}  // namespace hrt
