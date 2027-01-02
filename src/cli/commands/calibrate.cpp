#include "commands/calibrate.h"

#include <iostream>
#include <string>
#include <string_view>

#include "hrt/app/calibration.h"
#include "hrt/app/calibration_methods.h"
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

constexpr std::string_view kUsage =
    "usage: hrt calibrate --analyte <estradiol|testosterone> "
    "--method <exposure|exposure-ke|hybrid-mipd|ekf|ou-kalman|full-bayes> "
    "--from <ISO-8601> --to <ISO-8601> --step <duration> [--pd]";

}  // namespace

int cmd_calibrate(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(ctx, std::string(kUsage));
    }
    const auto method_value = args.find_value("method");
    if (method_value == nullptr) {
        return usage_error(ctx,
                           "missing required option: --method (expected " +
                               std::string(calibration_method_expected_list()) + "); " +
                               std::string(calibration_method_summary()));
    }
    const auto flags_status = args.require_flags({"analyte", "method", "from", "to", "step"});
    if (!flags_status.ok()) return usage_error(ctx, flags_status.error().message);

    const std::string method_id(*method_value);
    const CalibrationMethodInfo* method = find_calibration_method_info(method_id);
    if (method == nullptr) {
        return usage_error(ctx,
                           "unknown calibration method: " + method_id + " (expected " +
                               std::string(calibration_method_expected_list()) + "); " +
                               std::string(calibration_method_summary()));
    }
    const bool pd_model = args.has_flag("pd");
    if (pd_model && !method->supports_pd) {
        return usage_error(ctx, "--pd is not supported by method " + method_id);
    }

    const auto analyte = parse_analyte(*args.find_value("analyte"));
    if (!analyte.ok()) return report_error(ctx, with_field(analyte.error(), "analyte"));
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
        analyte.value(), method_id, from.value(), to.value(), step.value(), 10000, pd_model};
    auto outcome = run_calibration(session.value().vault, all_drugs(), request);
    if (!outcome.ok()) {
        Error error = outcome.error();
        if (error.code == ErrorCode::out_of_range &&
            error.message.find("max_rows") != std::string::npos) {
            error.message =
                "calibration exceeds 10000 rows; narrow the range or increase the step";
        }
        return report_error(ctx, error);
    }
    print_calibration_report(ctx.out, outcome.value());
    return 0;
}

}  // namespace hrt::cli
