#pragma once

#include "args.h"
#include "commands/command_context.h"

namespace hrt::cli {

int cmd_key_init(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
