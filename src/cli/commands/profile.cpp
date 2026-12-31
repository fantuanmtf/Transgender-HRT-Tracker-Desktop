#include "commands/profile.h"

#include "hrt/app/vault_service.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/profile.h"
#include "render/text_format.h"

namespace hrt::cli {

int cmd_profile_show(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt profile show");
    }
    const auto vault = load_vault_file(ctx.vault_path, all_drugs());
    if (!vault.ok()) return report_error(ctx, vault.error());
    ctx.out << "Direction: " << to_string(vault.value().profile.direction) << "\n";
    ctx.out << "Age: " << vault.value().profile.age_years << " years\n";
    ctx.out << "Height: " << format_cm_from_mm(vault.value().profile.height_mm) << " cm\n";
    ctx.out << "Weight: " << format_kg_from_g(vault.value().profile.weight_g) << " kg\n";
    return 0;
}

}  // namespace hrt::cli
