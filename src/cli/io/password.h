#pragma once

#include <istream>
#include <ostream>
#include <string>
#include <string_view>

#include "hrt/base/result.h"

namespace hrt::cli {

Result<std::string> read_line(std::istream& in, std::ostream& out, std::string_view prompt);
Result<std::string> read_password(std::istream& in, std::ostream& out, std::string_view prompt);

}  // namespace hrt::cli
