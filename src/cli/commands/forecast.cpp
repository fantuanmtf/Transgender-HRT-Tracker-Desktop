#include "commands/forecast.h"

#include <iostream>
#include <set>
#include <string>
#include <string_view>

#include "hrt/app/forecast.h"
#include "hrt/app/lab_overlay.h"
#include "hrt/app/vault_session.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "io/password.h"
#include "render/forecast_table.h"
#include "render/lab_overlay_table.h"

namespace hrt::cli {
namespace {

Error with_field(const Error& error, const char* field) {
    return Error{error.code, std::string("invalid ") + field + ": " + error.message};
}

}  // namespace

int cmd_forecast(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(ctx, "usage: hrt forecast --from <ISO-8601> --to <ISO-8601> --step <duration>");
    }
    const Status required = args.require_flags({"from", "to", "step"});
    if (!required.ok()) return usage_error(ctx, required.error().message);

    const auto from = parse_instant(*args.find_value("from"));
    if (!from.ok()) return report_error(ctx, with_field(from.error(), "from"));
    const auto to = parse_instant(*args.find_value("to"));
    if (!to.ok()) return report_error(ctx, with_field(to.error(), "to"));
    const auto step = parse_duration(*args.find_value("step"));
    if (!step.ok()) return report_error(ctx, with_field(step.error(), "step"));

    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());

    const ForecastRequest request{from.value(), to.value(), step.value(), 10000};
    const auto rows = build_forecast(session.value().vault.doses, all_drugs(), request);
    if (!rows.ok()) {
        Error error = rows.error();
        if (error.code == ErrorCode::out_of_range &&
            error.message.find("max_rows") != std::string::npos) {
            error.message = "forecast exceeds 10000 rows; narrow the range or increase the step";
        }
        return report_error(ctx, error);
    }
    print_forecast_table(ctx.out, rows.value());
    std::set<std::string> tracked_only;
    for (const auto& dose : session.value().vault.doses) {
        if (dose.at.seconds < from.value().seconds || dose.at.seconds > to.value().seconds) {
            continue;
        }
        const DrugSpec* drug = find_drug(dose.drug_id);
        if (drug != nullptr && !has_forecast(*drug)) {
            tracked_only.insert(dose.drug_id);
        }
    }
    if (!tracked_only.empty()) {
        ctx.out << "Tracked-only drugs not modeled in this forecast: ";
        bool first = true;
        for (const std::string& id : tracked_only) {
            if (!first) ctx.out << ", ";
            ctx.out << id;
            first = false;
        }
        ctx.out << ".\n";
    }
    const auto overlay =
        build_lab_overlay(session.value().vault.doses, all_drugs(),
                          session.value().vault.labs, from.value(), to.value());
    if (!overlay.ok()) return report_error(ctx, overlay.error());
    if (!overlay.value().empty()) {
        ctx.out << '\n';
        print_lab_overlay_table(ctx.out, overlay.value());
    }
    ctx.out << "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n";
    return 0;
}

}  // namespace hrt::cli
