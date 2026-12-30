#include "commands/profile.h"

#include <iostream>
#include <string_view>

#include "hrt/app/vault_session.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/profile.h"
#include "io/password.h"
#include "render/text_format.h"

namespace hrt::cli {

int cmd_profile_show(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt profile show");
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    const Profile& profile = session.value().vault.profile;
    ctx.out << "Direction: " << to_string(profile.direction) << "\n";
    ctx.out << "Age: " << profile.age_years << " years\n";
    ctx.out << "Height: " << format_cm_from_mm(profile.height_mm) << " cm\n";
    ctx.out << "Weight: " << format_kg_from_g(profile.weight_g) << " kg\n";
    return 0;
}

}  // namespace hrt::cli
