#pragma once

#include "args.h"
#include "command_context.h"

namespace hrt::cli {

int cmd_dose_add(const CliArgs& args, CliContext& ctx);
int cmd_dose_list(const CliArgs& args, CliContext& ctx);
int cmd_dose_remove(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
