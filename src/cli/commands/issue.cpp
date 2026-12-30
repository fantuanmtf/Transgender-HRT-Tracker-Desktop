#include "commands/issue.h"

namespace hrt::cli {

int cmd_issue(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt issue");
    }
    ctx.out << "https://github.com/fantuanmtf/Transgender-HRT-Tracker-Desktop/issues\n";
    return 0;
}

}  // namespace hrt::cli
