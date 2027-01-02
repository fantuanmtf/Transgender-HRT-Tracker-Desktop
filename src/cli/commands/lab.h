#pragma once

#include "args.h"
#include "commands/command_context.h"

namespace hrt::cli {

int cmd_lab_add(const CliArgs& args, CliContext& ctx);
int cmd_lab_list(const CliArgs& args, CliContext& ctx);
int cmd_lab_remove(const CliArgs& args, CliContext& ctx);
int cmd_lab_import(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
