#include "commands/forecast.h"

#include "hrt/app/forecast.h"
#include "hrt/app/vault_service.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "render/forecast_table.h"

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

    const auto loaded = load_vault_file(ctx.vault_path, all_drugs());
    if (!loaded.ok()) return report_error(ctx, loaded.error());

    const ForecastRequest request{from.value(), to.value(), step.value(), 10000};
    const auto rows = build_forecast(loaded.value().doses, all_drugs(), request);
    if (!rows.ok()) {
        Error error = rows.error();
        if (error.code == ErrorCode::out_of_range &&
            error.message.find("max_rows") != std::string::npos) {
            error.message = "forecast exceeds 10000 rows; narrow the range or increase the step";
        }
        return report_error(ctx, error);
    }
    print_forecast_table(ctx.out, rows.value());
    ctx.out << "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n";
    return 0;
}

}  // namespace hrt::cli
