#pragma once

#include "args.h"
#include "command_context.h"

namespace hrt::cli {

int cmd_issue(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
