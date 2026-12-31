#include "commands/dose.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/app/vault_session.h"
#include "hrt/base/decimal.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/drugs/common/gel_dose.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/schedule.h"
#include "hrt/store/vault.h"
#include "io/password.h"
#include "render/text_format.h"

namespace hrt::cli {
namespace {

Error with_field(const Error& error, const char* field) {
    return Error{error.code, std::string("invalid ") + field + ": " + error.message};
}

std::string format_dose_display(const DrugSpec* drug, std::int64_t dose_ug) {
    if (drug != nullptr && is_gel_dose(*drug)) {
        const auto grams = gel_milli_grams_from_ug(*drug, dose_ug);
        if (grams.ok()) {
            return format_mg_from_ug(dose_ug) + " mg (" +
                   format_mg_from_ug(static_cast<std::int64_t>(grams.value())) +
                   " g gel)";
        }
    }
    return format_mg_from_ug(dose_ug) + " mg";
}

std::string pad(const std::string& cell, std::size_t width) {
    if (cell.size() >= width) return cell;
    return cell + std::string(width - cell.size(), ' ');
}

void print_dose_rows(std::ostream& out, const std::vector<DoseEvent>& doses) {
    std::array<std::string, 4> header{"ID", "AT (UTC)", "DRUG", "DOSE"};
    std::vector<std::array<std::string, 4>> rows;
    std::array<std::size_t, 4> widths{header[0].size(), header[1].size(), header[2].size(),
                                      header[3].size()};
    for (const DoseEvent& dose : doses) {
        const DrugSpec* drug = find_drug(dose.drug_id);
        std::array<std::string, 4> row{std::to_string(dose.id), format_instant(dose.at),
                                       dose.drug_id, format_dose_display(drug, dose.dose_ug)};
        for (std::size_t i = 0; i < 4; ++i) {
            if (row[i].size() > widths[i]) widths[i] = row[i].size();
        }
        rows.push_back(std::move(row));
    }
    auto emit = [&](const std::array<std::string, 4>& row) {
        out << pad(row[0], widths[0]) << " | " << pad(row[1], widths[1]) << " | "
            << pad(row[2], widths[2]) << " | " << pad(row[3], widths[3]) << "\n";
    };
    emit(header);
    for (const auto& row : rows) emit(row);
}

}  // namespace

int cmd_dose_add(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(ctx,
                           "usage: hrt dose add --drug <id> (--mg <mg> | --gel-grams <g>) "
                           "--at <ISO-8601> [--every <duration> --count <n>]");
    }
    const Status required = args.require_flags({"drug", "at"});
    if (!required.ok()) return usage_error(ctx, required.error().message);
    const bool has_every = args.has_flag("every");
    const bool has_count = args.has_flag("count");
    if (has_every != has_count) {
        return usage_error(ctx, "--every and --count must be provided together");
    }

    const std::string& drug_id = *args.find_value("drug");
    const DrugSpec* drug = find_drug(drug_id);
    if (drug == nullptr) {
        return report_error(ctx, Error{ErrorCode::not_found, "unknown drug: " + drug_id});
    }

    std::int64_t dose_ug = 0;
    if (is_gel_dose(*drug)) {
        if (args.has_flag("mg")) {
            return usage_error(ctx, "gel drug " + drug_id +
                                        " requires --gel-grams, not --mg");
        }
        if (!args.has_flag("gel-grams")) {
            return usage_error(ctx, "missing required option: --gel-grams");
        }
        const auto gel = gel_dose_ug_from_grams(*drug, *args.find_value("gel-grams"));
        if (!gel.ok()) return report_error(ctx, with_field(gel.error(), "gel-grams"));
        dose_ug = gel.value();
    } else {
        if (args.has_flag("gel-grams")) {
            return usage_error(ctx, "drug " + drug_id +
                                        " does not accept --gel-grams; use --mg");
        }
        if (!args.has_flag("mg")) {
            return usage_error(ctx, "missing required option: --mg");
        }
        const auto mg = parse_scaled_decimal(*args.find_value("mg"), 3,
                                             static_cast<std::uint64_t>(
                                                 std::numeric_limits<std::int64_t>::max()));
        if (!mg.ok()) return report_error(ctx, with_field(mg.error(), "mg"));
        if (mg.value() == 0) {
            return report_error(ctx, Error{ErrorCode::invalid_argument,
                                           "dose must be greater than 0"});
        }
        dose_ug = static_cast<std::int64_t>(mg.value());
    }

    const auto at = parse_instant(*args.find_value("at"));
    if (!at.ok()) return report_error(ctx, with_field(at.error(), "at"));

    std::vector<Instant> instants;
    if (has_every) {
        const auto every = parse_duration(*args.find_value("every"));
        if (!every.ok()) return report_error(ctx, with_field(every.error(), "every"));
        const auto count = parse_scaled_decimal(*args.find_value("count"), 0, 10000);
        if (!count.ok()) return report_error(ctx, with_field(count.error(), "count"));
        if (count.value() < 2) {
            return report_error(ctx, Error{ErrorCode::out_of_range,
                                           "count must be between 2 and 10000"});
        }
        const auto expanded = expand_schedule(at.value(), every.value(),
                                              static_cast<std::uint32_t>(count.value()));
        if (!expanded.ok()) return report_error(ctx, expanded.error());
        instants = expanded.value();
    } else {
        instants.push_back(at.value());
    }

    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    const auto next = next_dose_id(vault);
    if (!next.ok()) return report_error(ctx, next.error());

    std::uint64_t next_id = next.value();
    std::vector<DoseEvent> added;
    added.reserve(instants.size());
    std::string output;
    for (const Instant instant : instants) {
        if (next_id == 0 ||
            next_id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return report_error(ctx, Error{ErrorCode::out_of_range, "dose id overflow"});
        }
        DoseEvent event{next_id, drug_id, dose_ug, instant};
        added.push_back(event);
        output += "Added dose " + std::to_string(event.id) + ": " + drug_id + " " +
                  format_dose_display(drug, dose_ug) + " at " + format_instant(instant) + "\n";
        ++next_id;
    }
    vault.doses.insert(vault.doses.end(), added.begin(), added.end());
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << output;
    return 0;
}

int cmd_dose_list(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt dose list");
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    if (session.value().vault.doses.empty()) {
        ctx.out << "No doses recorded.\n";
        return 0;
    }
    print_dose_rows(ctx.out, session.value().vault.doses);
    return 0;
}

int cmd_dose_remove(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt dose remove <dose-id>");
    }
    const auto parsed_id = parse_scaled_decimal(
        args.positionals[0], 0, std::numeric_limits<std::uint64_t>::max());
    if (!parsed_id.ok()) return report_error(ctx, with_field(parsed_id.error(), "dose-id"));
    if (parsed_id.value() == 0) {
        return report_error(ctx, Error{ErrorCode::invalid_argument,
                                       "dose id must be greater than 0"});
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    const auto it = std::find_if(vault.doses.begin(), vault.doses.end(),
                                 [&](const DoseEvent& dose) {
                                     return dose.id == parsed_id.value();
                                 });
    if (it == vault.doses.end()) {
        return report_error(ctx, Error{ErrorCode::not_found, "dose not found"});
    }
    vault.doses.erase(it);
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Removed dose " << parsed_id.value() << ".\n";
    return 0;
}

}  // namespace hrt::cli
