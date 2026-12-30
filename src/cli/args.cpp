#include "args.h"

namespace hrt::cli {

bool CliArgs::has_flag(std::string_view name) const noexcept {
    for (const auto& option : options) {
        if (option.first == name) return true;
    }
    return false;
}

const std::string* CliArgs::find_value(std::string_view name) const noexcept {
    for (const auto& option : options) {
        if (option.first == name) return &option.second;
    }
    return nullptr;
}

Status CliArgs::require_flags(std::initializer_list<std::string_view> names) const {
    for (const std::string_view name : names) {
        if (!has_flag(name)) {
            return Status::err(ErrorCode::invalid_argument,
                              "missing required flag: --" + std::string(name));
        }
    }
    return Status::ok(std::monostate{});
}

Result<CliArgs> parse_cli_args(std::span<const std::string> tokens,
                               std::span<const FlagSpec> specs) {
    CliArgs args;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const std::string& token = tokens[i];
        if (token.starts_with("--")) {
            if (token.size() == 2) {
                return Result<CliArgs>::err(ErrorCode::invalid_argument,
                                            "unknown option: --");
            }
            const std::string_view name(token.data() + 2, token.size() - 2);
            const FlagSpec* spec = nullptr;
            for (const FlagSpec& candidate : specs) {
                if (candidate.name == name) {
                    spec = &candidate;
                    break;
                }
            }
            if (spec == nullptr) {
                return Result<CliArgs>::err(ErrorCode::invalid_argument,
                                            "unknown option: " + token);
            }
            if (args.has_flag(name)) {
                return Result<CliArgs>::err(ErrorCode::invalid_argument,
                                            "duplicate option: " + token);
            }
            if (!spec->takes_value) {
                args.options.emplace_back(std::string(name), std::string());
                continue;
            }
            if (i + 1 >= tokens.size() || tokens[i + 1].starts_with("--")) {
                return Result<CliArgs>::err(ErrorCode::invalid_argument,
                                            "missing value for option: " + token);
            }
            args.options.emplace_back(std::string(name), tokens[i + 1]);
            ++i;
        } else {
            args.positionals.push_back(token);
        }
    }
    return Result<CliArgs>::ok(std::move(args));
}

}  // namespace hrt::cli
