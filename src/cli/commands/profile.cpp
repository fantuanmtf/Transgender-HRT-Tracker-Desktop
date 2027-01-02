#include "commands/profile.h"

#include <iostream>
#include <string>
#include <string_view>

#include "hrt/app/vault_session.h"
#include "hrt/base/decimal_format.h"
#include "hrt/drugs/catalog.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/model/lab_result.h"
#include "hrt/model/profile.h"
#include "io/password.h"
#include "render/text_format.h"

namespace hrt::cli {
namespace {

void print_profile_fields(std::ostream& out, const Profile& profile) {
    out << "Direction: " << to_string(profile.direction) << "\n";
    out << "Age: " << profile.age_years << " years\n";
    out << "Height: " << format_cm_from_mm(profile.height_mm) << " cm\n";
    out << "Weight: " << format_kg_from_g(profile.weight_g) << " kg\n";
    out << "Gonadectomy: " << to_string(profile.gonadectomy) << "\n";
    out << "Baseline testosterone: ";
    if (profile.baseline_testosterone_pg_ml == 0) {
        out << "not set\n";
    } else {
        out << format_scaled_decimal(profile.baseline_testosterone_pg_ml, 2) << " pg/mL\n";
    }
}

}  // namespace

int cmd_profile_show(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt profile show");
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    print_profile_fields(ctx.out, session.value().vault.profile);
    return 0;
}

int cmd_profile_update(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(ctx, "usage: hrt profile update [--gonadectomy <state>] "
                                "[--baseline-testosterone <value> --unit <unit>]");
    }
    const auto* gonadectomy_text = args.find_value("gonadectomy");
    const auto* baseline_text = args.find_value("baseline-testosterone");
    const auto* unit_text = args.find_value("unit");
    if (gonadectomy_text == nullptr && baseline_text == nullptr) {
        return usage_error(ctx, "profile update requires --gonadectomy or --baseline-testosterone");
    }
    if (baseline_text == nullptr && unit_text != nullptr) {
        return usage_error(ctx, "--unit requires --baseline-testosterone");
    }
    if (baseline_text != nullptr && unit_text == nullptr) {
        return usage_error(ctx, "missing required option: --unit");
    }
    Gonadectomy new_gonadectomy = Gonadectomy::none;
    bool has_gonadectomy = false;
    if (gonadectomy_text != nullptr) {
        const auto parsed = parse_gonadectomy(*gonadectomy_text);
        if (!parsed.ok()) return report_error(ctx, parsed.error());
        new_gonadectomy = parsed.value();
        has_gonadectomy = true;
    }
    std::int64_t new_baseline = 0;
    if (baseline_text != nullptr) {
        const auto parsed = parse_lab_value(Analyte::testosterone, *baseline_text, *unit_text);
        if (!parsed.ok()) return report_error(ctx, parsed.error());
        new_baseline = parsed.value();
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault updated = session.value().vault;
    if (has_gonadectomy) updated.profile.gonadectomy = new_gonadectomy;
    if (baseline_text != nullptr) updated.profile.baseline_testosterone_pg_ml = new_baseline;
    const Status validation = validate_profile(updated.profile);
    if (!validation.ok()) return report_error(ctx, validation.error());
    VaultSession active = session.value();
    active.vault = std::move(updated);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Updated profile.\n";
    if (has_gonadectomy) ctx.out << "Gonadectomy: " << to_string(new_gonadectomy) << "\n";
    if (baseline_text != nullptr) {
        ctx.out << "Baseline testosterone: ";
        if (new_baseline == 0) {
            ctx.out << "not set\n";
        } else {
            ctx.out << format_scaled_decimal(new_baseline, 2) << " pg/mL\n";
        }
    }
    return 0;
}

}  // namespace hrt::cli
