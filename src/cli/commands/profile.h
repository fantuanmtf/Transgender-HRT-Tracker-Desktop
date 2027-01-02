#pragma once

#include "args.h"
#include "command_context.h"

namespace hrt::cli {

int cmd_profile_show(const CliArgs& args, CliContext& ctx);
int cmd_profile_update(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
