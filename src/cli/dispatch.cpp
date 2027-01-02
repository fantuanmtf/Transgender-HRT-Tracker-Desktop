#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "args.h"
#include "commands/calibrate.h"
#include "commands/command_context.h"
#include "commands/dose.h"
#include "commands/drugs.h"
#include "commands/forecast.h"
#include "commands/init.h"
#include "commands/issue.h"
#include "commands/journal.h"
#include "commands/key.h"
#include "commands/lab.h"
#include "commands/profile.h"
#include "commands/version.h"
#include "dispatch.h"
#include "hrt/store/vault_path.h"

namespace hrt::cli {
namespace {

using hrt::cli::CliArgs;
using hrt::cli::CliContext;
using hrt::cli::FlagSpec;

void print_usage(std::ostream& out) {
    out << "Usage: hrt [--vault PATH] <command> [options]\n"
        << "Commands:\n"
        << "  version\n"
        << "  help\n"
        << "  init --direction <feminizing|masculinizing> --age <years> --height-cm <cm> --weight-kg <kg>\n"
        << "  key init --direction <feminizing|masculinizing> --age <years> --height-cm <cm> --weight-kg <kg>\n"
        << "  profile show\n"
        << "  profile update [--gonadectomy <none|hysterectomy_only|gonadectomy>] "
           "[--baseline-testosterone <value> --unit <pg/mL|ng/dL|ng/mL>]\n"
        << "  drugs\n"
        << "  drug show <drug-id>\n"
        << "  dose add --drug <drug-id> (--mg <mg> | --gel-grams <g>) --at <ISO-8601> "
           "[--every <duration> --count <n>]\n"
        << "  dose list\n"
        << "  dose remove <dose-id>\n"
        << "  lab add --analyte <analyte> --value <value> --unit <unit> --at <ISO-8601>\n"
        << "  lab import <file>\n"
        << "  lab list\n"
        << "  lab remove <lab-id>\n"
        << "  journal add --text <text> [--at <ISO-8601>]\n"
        << "  journal list\n"
        << "  journal show <journal-id>\n"
        << "  journal edit <journal-id> --text <text>\n"
        << "  journal remove <journal-id>\n"
        << "  journal search <query>\n"
        << "  forecast --from <ISO-8601> --to <ISO-8601> --step <duration> [--pd]\n"
        << "  calibrate --analyte <estradiol|testosterone> --method <exposure|exposure-ke|hybrid-mipd|ekf|ou-kalman|full-bayes> "
           "--from <ISO-8601> --to <ISO-8601> --step <duration> [--pd]\n"
        << "  issue\n";
}

int top_usage(std::ostream& err, std::string_view message) {
    if (!message.empty()) err << "hrt: error: " << message << "\n";
    print_usage(err);
    return 2;
}

std::vector<std::string> tail(const std::vector<std::string>& tokens, std::size_t skip) {
    if (skip >= tokens.size()) return {};
    return std::vector<std::string>(tokens.begin() + static_cast<std::ptrdiff_t>(skip),
                                    tokens.end());
}

bool parse_for(const std::vector<std::string>& tokens, std::span<const FlagSpec> specs,
               CliArgs& out, CliContext& ctx) {
    const auto parsed = parse_cli_args(tokens, specs);
    if (!parsed.ok()) {
        usage_error(ctx, parsed.error().message);
        return false;
    }
    out = parsed.value();
    return true;
}

}  // namespace

int run(int argc, char** argv) {
    std::vector<std::string> tokens;
    for (int i = 1; i < argc; ++i) tokens.emplace_back(argv[i]);

    std::filesystem::path vault_path;
    bool has_vault = false;
    std::size_t index = 0;
    while (index < tokens.size() && tokens[index].starts_with("--")) {
        if (tokens[index] != "--vault") {
            return top_usage(std::cerr, "unknown option: " + tokens[index]);
        }
        if (index + 1 >= tokens.size() || tokens[index + 1].empty() ||
            tokens[index + 1].starts_with("--")) {
            return top_usage(std::cerr, "missing value for option: --vault");
        }
        vault_path = tokens[index + 1];
        has_vault = true;
        index += 2;
    }
    if (index >= tokens.size()) return top_usage(std::cerr, "");
    const std::string command = tokens[index++];
    const std::vector<std::string> rest(tokens.begin() + static_cast<std::ptrdiff_t>(index),
                                        tokens.end());
    if (command == "help") {
        if (!rest.empty()) return top_usage(std::cerr, "usage: hrt help");
        print_usage(std::cout);
        return 0;
    }
    const bool needs_vault = command == "init" || command == "key" || command == "profile" ||
                             command == "dose" || command == "lab" || command == "journal" ||
                             command == "forecast" || command == "calibrate";
    if (needs_vault && !has_vault) {
        const auto default_path = default_vault_path();
        if (!default_path.ok()) {
            std::cerr << "hrt: error: " << default_path.error().message << "\n";
            return exit_code_for(default_path.error().code);
        }
        vault_path = default_path.value();
    }
    CliContext ctx{vault_path, std::cout, std::cerr};
    const std::span<const FlagSpec> none;

    if (command == "version") {
        CliArgs args;
        if (!parse_for(rest, none, args, ctx)) return 2;
        return cmd_version(args, ctx);
    }
    if (command == "issue") {
        CliArgs args;
        if (!parse_for(rest, none, args, ctx)) return 2;
        return cmd_issue(args, ctx);
    }
    if (command == "init") {
        constexpr FlagSpec specs[] = {{"direction", true}, {"age", true},
                                      {"height-cm", true}, {"weight-kg", true}};
        CliArgs args;
        if (!parse_for(rest, specs, args, ctx)) return 2;
        return cmd_init(args, ctx);
    }
    if (command == "key") {
        if (!rest.empty() && rest[0] == "migrate") {
            constexpr FlagSpec specs[] = {{"to", true}};
            CliArgs args;
            if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
            return cmd_key_migrate(args, ctx);
        }
        if (rest.empty() || rest[0] != "init") {
            return usage_error(ctx,
                "usage: hrt key init --direction <feminizing|masculinizing> --age <years> "
                "--height-cm <cm> --weight-kg <kg>");
        }
        constexpr FlagSpec specs[] = {{"direction", true}, {"age", true},
                                      {"height-cm", true}, {"weight-kg", true}};
        CliArgs args;
        if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
        return cmd_key_init(args, ctx);
    }
    if (command == "drugs") {
        CliArgs args;
        if (!parse_for(rest, none, args, ctx)) return 2;
        return cmd_drugs(args, ctx);
    }
    if (command == "profile") {
        if (rest.empty()) {
            return usage_error(ctx, "usage: hrt profile <show|update>");
        }
        if (rest[0] == "show") {
            CliArgs args;
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_profile_show(args, ctx);
        }
        if (rest[0] == "update") {
            constexpr FlagSpec specs[] = {{"gonadectomy", true},
                                          {"baseline-testosterone", true}, {"unit", true}};
            CliArgs args;
            if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
            return cmd_profile_update(args, ctx);
        }
        return usage_error(ctx, "usage: hrt profile <show|update>");
    }
    if (command == "drug") {
        if (rest.empty() || rest[0] != "show") {
            return usage_error(ctx, "usage: hrt drug show <drug-id>");
        }
        CliArgs args;
        if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
        return cmd_drug_show(args, ctx);
    }
    if (command == "dose") {
        if (rest.empty()) return usage_error(ctx, "usage: hrt dose <add|list|remove>");
        const std::string& sub = rest[0];
        CliArgs args;
        if (sub == "add") {
            constexpr FlagSpec specs[] = {{"drug", true}, {"mg", true}, {"gel-grams", true},
                                          {"at", true}, {"every", true}, {"count", true}};
            if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
            return cmd_dose_add(args, ctx);
        }
        if (sub == "list") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_dose_list(args, ctx);
        }
        if (sub == "remove") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_dose_remove(args, ctx);
        }
        return usage_error(ctx, "usage: hrt dose <add|list|remove>");
    }
    if (command == "lab") {
        if (rest.empty()) return usage_error(ctx, "usage: hrt lab <add|import|list|remove>");
        const std::string& sub = rest[0];
        CliArgs args;
        if (sub == "add") {
            constexpr FlagSpec specs[] = {{"analyte", true}, {"value", true}, {"unit", true},
                                          {"at", true}};
            if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
            return cmd_lab_add(args, ctx);
        }
        if (sub == "import") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_lab_import(args, ctx);
        }
        if (sub == "list") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_lab_list(args, ctx);
        }
        if (sub == "remove") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_lab_remove(args, ctx);
        }
        return usage_error(ctx, "usage: hrt lab <add|import|list|remove>");
    }
    if (command == "journal") {
        if (rest.empty()) {
            return usage_error(ctx,
                               "usage: hrt journal <add|list|show|edit|remove|search>");
        }
        const std::string& sub = rest[0];
        CliArgs args;
        if (sub == "add") {
            constexpr FlagSpec specs[] = {{"text", true}, {"at", true}};
            if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
            return cmd_journal_add(args, ctx);
        }
        if (sub == "list") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_journal_list(args, ctx);
        }
        if (sub == "show") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_journal_show(args, ctx);
        }
        if (sub == "edit") {
            constexpr FlagSpec specs[] = {{"text", true}};
            if (!parse_for(tail(rest, 1), specs, args, ctx)) return 2;
            return cmd_journal_edit(args, ctx);
        }
        if (sub == "remove") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_journal_remove(args, ctx);
        }
        if (sub == "search") {
            if (!parse_for(tail(rest, 1), none, args, ctx)) return 2;
            return cmd_journal_search(args, ctx);
        }
        return usage_error(ctx, "usage: hrt journal <add|list|show|edit|remove|search>");
    }
    if (command == "forecast") {
        constexpr FlagSpec specs[] = {{"from", true}, {"to", true}, {"step", true}, {"pd", false}};
        CliArgs args;
        if (!parse_for(rest, specs, args, ctx)) return 2;
        return cmd_forecast(args, ctx);
    }
    if (command == "calibrate") {
        constexpr FlagSpec specs[] = {{"analyte", true}, {"method", true}, {"from", true},
                                      {"to", true}, {"step", true}, {"pd", false}};
        CliArgs args;
        if (!parse_for(rest, specs, args, ctx)) return 2;
        return cmd_calibrate(args, ctx);
    }
    return usage_error(ctx, "unknown command: " + command);
}

}  // namespace hrt::cli
