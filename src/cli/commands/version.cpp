#include "commands/version.h"

#include "hrt/version.h"

namespace hrt::cli {

int cmd_version(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt version");
    }
    ctx.out << "hrt " << hrt::version_string() << "\n";
    return 0;
}

}  // namespace hrt::cli
