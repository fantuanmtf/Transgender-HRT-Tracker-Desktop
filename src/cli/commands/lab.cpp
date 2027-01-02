#include "commands/lab.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

#include "hrt/app/lab_csv.h"
#include "hrt/app/vault_session.h"
#include "hrt/base/decimal.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/lab_result.h"
#include "hrt/store/vault.h"
#include "io/password.h"
#include "render/lab_table.h"

namespace hrt::cli {
namespace {

Error with_field(const Error& error, const char* field) {
    return Error{error.code, std::string("invalid ") + field + ": " + error.message};
}

}  // namespace

int cmd_lab_add(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(
            ctx,
            "usage: hrt lab add --analyte <analyte> --value <value> --unit <unit> --at <ISO-8601>");
    }
    const Status required = args.require_flags({"analyte", "value", "unit", "at"});
    if (!required.ok()) return usage_error(ctx, required.error().message);

    const auto analyte = parse_analyte(*args.find_value("analyte"));
    if (!analyte.ok()) return report_error(ctx, with_field(analyte.error(), "analyte"));
    const auto value = parse_lab_value(analyte.value(), *args.find_value("value"),
                                       *args.find_value("unit"));
    if (!value.ok()) return report_error(ctx, with_field(value.error(), "value"));
    const auto at = parse_instant(*args.find_value("at"));
    if (!at.ok()) return report_error(ctx, with_field(at.error(), "at"));

    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    const auto next = next_lab_id(vault);
    if (!next.ok()) return report_error(ctx, next.error());
    if (next.value() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return report_error(ctx, Error{ErrorCode::out_of_range, "lab id overflow"});
    }

    LabResult lab{next.value(), analyte.value(), value.value(),
                  std::string(canonical_lab_unit(analyte.value())), at.value()};
    const Status valid = validate_lab_result(lab);
    if (!valid.ok()) return report_error(ctx, valid.error());
    const std::string output = "Added lab " + std::to_string(lab.id) + ": " +
                              std::string(to_string(lab.analyte)) + " " +
                              format_lab_value(lab) + " at " + format_instant(lab.at) + "\n";
    vault.labs.push_back(lab);
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << output;
    return 0;
}

int cmd_lab_list(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt lab list");
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    if (session.value().vault.labs.empty()) {
        ctx.out << "No labs recorded.\n";
        return 0;
    }
    print_lab_table(ctx.out, session.value().vault.labs);
    return 0;
}

int cmd_lab_remove(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt lab remove <lab-id>");
    }
    const auto parsed_id = parse_scaled_decimal(
        args.positionals[0], 0, std::numeric_limits<std::uint64_t>::max());
    if (!parsed_id.ok()) return report_error(ctx, with_field(parsed_id.error(), "lab-id"));
    if (parsed_id.value() == 0) {
        return report_error(ctx, Error{ErrorCode::invalid_argument,
                                       "lab id must be greater than 0"});
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    const auto it = std::find_if(vault.labs.begin(), vault.labs.end(),
                                 [&](const LabResult& lab) {
                                     return lab.id == parsed_id.value();
                                 });
    if (it == vault.labs.end()) {
        return report_error(ctx, Error{ErrorCode::not_found, "lab not found"});
    }
    vault.labs.erase(it);
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Removed lab " << parsed_id.value() << ".\n";
    return 0;
}

int cmd_lab_import(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt lab import <file>");
    }
    std::ifstream input(args.positionals[0], std::ios::binary);
    if (!input) {
        return report_error(ctx, Error{ErrorCode::io_error,
                                       "cannot open lab import file: " + args.positionals[0]});
    }
    const std::string content((std::istreambuf_iterator<char>(input)),
                              std::istreambuf_iterator<char>());
    if (input.bad()) {
        return report_error(ctx, Error{ErrorCode::io_error,
                                       "cannot read lab import file: " + args.positionals[0]});
    }
    const auto parsed = parse_lab_csv(content);
    if (!parsed.ok()) return report_error(ctx, parsed.error());

    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    auto next = next_lab_id(vault);
    if (!next.ok()) return report_error(ctx, next.error());
    for (const CsvLabRow& row : parsed.value()) {
        if (next.value() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return report_error(ctx, Error{ErrorCode::out_of_range, "lab id overflow"});
        }
        LabResult lab{next.value(), row.analyte, row.value_hundredths, row.unit, row.at};
        const Status valid = validate_lab_result(lab);
        if (!valid.ok()) return report_error(ctx, valid.error());
        vault.labs.push_back(std::move(lab));
        const auto bumped = next_lab_id(vault);
        if (!bumped.ok()) return report_error(ctx, bumped.error());
        next = bumped;
    }
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Imported " << parsed.value().size() << " lab(s).\n";
    return 0;
}

}  // namespace hrt::cli
