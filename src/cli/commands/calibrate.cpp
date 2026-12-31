#include "commands/calibrate.h"

#include <iostream>
#include <string_view>

#include "hrt/app/calibration.h"
#include "hrt/app/vault_session.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/fit/method.h"
#include "io/password.h"
#include "render/calibration_report.h"

namespace hrt::cli {
namespace {

Error with_field(const Error& error, const char* field) {
    return Error{error.code, std::string("invalid ") + field + ": " + error.message};
}

}  // namespace

int cmd_calibrate(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(
            ctx,
            "usage: hrt calibrate --analyte <estradiol|testosterone> "
            "--method <exposure|exposure-ke> --from <ISO-8601> --to <ISO-8601> "
            "--step <duration>");
    }
    if (args.find_value("method") == nullptr) {
        return usage_error(ctx,
                           "missing required option: --method (expected exposure or exposure-ke)");
    }
    const Status required =
        args.require_flags({"analyte", "method", "from", "to", "step"});
    if (!required.ok()) return usage_error(ctx, required.error().message);

    const auto analyte = parse_analyte(*args.find_value("analyte"));
    if (!analyte.ok()) return report_error(ctx, with_field(analyte.error(), "analyte"));
    const auto method = parse_calibration_method(*args.find_value("method"));
    if (!method.ok()) return usage_error(ctx, method.error().message);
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

    const CalibrationRequest request{
        analyte.value(), std::string(*args.find_value("method")), from.value(), to.value(),
        step.value(), 10000};
    const auto outcome = run_calibration(session.value().vault, all_drugs(), request);
    if (!outcome.ok()) {
        Error error = outcome.error();
        if (error.code == ErrorCode::out_of_range &&
            error.message.find("max_rows") != std::string::npos) {
            error.message = "calibration exceeds 10000 rows; narrow the range or increase the step";
        }
        return report_error(ctx, error);
    }
    print_calibration_report(ctx.out, outcome.value());
    return 0;
}

}  // namespace hrt::cli
