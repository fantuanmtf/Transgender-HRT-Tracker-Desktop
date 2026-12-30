#pragma once

#include <filesystem>
#include <ostream>
#include <string_view>

#include "exit_code.h"
#include "hrt/base/result.h"

namespace hrt::cli {

struct CliContext {
    std::filesystem::path vault_path;
    std::ostream& out;
    std::ostream& err;
};

inline int report_error(const CliContext& ctx, const Error& error) {
    ctx.err << "hrt: error: " << error.message << "\n";
    return exit_code_for(error.code);
}

inline int usage_error(const CliContext& ctx, std::string_view message) {
    ctx.err << "hrt: error: " << message << "\n";
    return static_cast<int>(ExitCode::usage);
}

}  // namespace hrt::cli
