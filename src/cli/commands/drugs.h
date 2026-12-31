#pragma once

#include "args.h"
#include "command_context.h"

namespace hrt::cli {

int cmd_drugs(const CliArgs& args, CliContext& ctx);
int cmd_drug_show(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
