#pragma once

#include "args.h"
#include "commands/command_context.h"

namespace hrt::cli {

int cmd_journal_add(const CliArgs& args, CliContext& ctx);
int cmd_journal_list(const CliArgs& args, CliContext& ctx);
int cmd_journal_show(const CliArgs& args, CliContext& ctx);
int cmd_journal_edit(const CliArgs& args, CliContext& ctx);
int cmd_journal_remove(const CliArgs& args, CliContext& ctx);
int cmd_journal_search(const CliArgs& args, CliContext& ctx);

}  // namespace hrt::cli
