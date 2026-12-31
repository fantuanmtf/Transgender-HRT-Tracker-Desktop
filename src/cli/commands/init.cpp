#include "commands/init.h"

#include <filesystem>
#include <system_error>

#include "hrt/app/vault_service.h"
#include "hrt/base/decimal.h"
#include "hrt/model/profile.h"
#include "hrt/store/vault.h"

namespace hrt::cli {
namespace {

Error with_field(const Error& error, const char* field) {
    return Error{error.code, std::string("invalid ") + field + ": " + error.message};
}

}  // namespace

int cmd_init(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(ctx, "usage: hrt init --direction <d> --age <years> --height-cm <cm> --weight-kg <kg>");
    }
    const Status required =
        args.require_flags({"direction", "age", "height-cm", "weight-kg"});
    if (!required.ok()) return usage_error(ctx, required.error().message);

    const auto direction = parse_direction(*args.find_value("direction"));
    if (!direction.ok()) return report_error(ctx, direction.error());

    const auto age = parse_scaled_decimal(*args.find_value("age"), 0, 130);
    if (!age.ok()) return report_error(ctx, with_field(age.error(), "age"));

    const auto height = parse_scaled_decimal(*args.find_value("height-cm"), 1, 2500);
    if (!height.ok()) return report_error(ctx, with_field(height.error(), "height-cm"));

    const auto weight = parse_scaled_decimal(*args.find_value("weight-kg"), 3, 400000);
    if (!weight.ok()) return report_error(ctx, with_field(weight.error(), "weight-kg"));

    const Profile profile{direction.value(), static_cast<std::uint16_t>(age.value()),
                          static_cast<std::uint32_t>(height.value()),
                          static_cast<std::uint32_t>(weight.value())};
    const Status valid = validate_profile(profile);
    if (!valid.ok()) return report_error(ctx, valid.error());

    std::error_code ec;
    const bool exists = std::filesystem::exists(ctx.vault_path, ec);
    if (ec) {
        return report_error(ctx, Error{ErrorCode::io_error,
                                       "cannot check vault path: " + ec.message()});
    }
    if (exists) {
        return report_error(ctx, Error{ErrorCode::invalid_argument,
                                       "vault already exists at " + ctx.vault_path.string()});
    }

    Vault vault;
    vault.profile = profile;
    const Status saved = save_vault_file(ctx.vault_path, vault);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Created vault at " << ctx.vault_path.string() << "\n";
    return 0;
}

}  // namespace hrt::cli
