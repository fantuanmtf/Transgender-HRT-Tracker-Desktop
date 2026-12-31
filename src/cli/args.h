#pragma once

#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hrt/base/result.h"

namespace hrt::cli {

struct FlagSpec {
    std::string_view name;
    bool takes_value;
};

struct CliArgs {
    std::vector<std::string> positionals;
    std::vector<std::pair<std::string, std::string>> options;

    bool has_flag(std::string_view name) const noexcept;
    const std::string* find_value(std::string_view name) const noexcept;
    Status require_flags(std::initializer_list<std::string_view> names) const;
};

Result<CliArgs> parse_cli_args(std::span<const std::string> tokens,
                               std::span<const FlagSpec> specs);

}  // namespace hrt::cli
