#include "commands/key.h"

#include <string_view>

#include "exit_code.h"
#include "hrt/base/decimal.h"
#include "io/password.h"

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>

#include "hrt/app/key_service.h"
#include "hrt/app/vault_session.h"
#include "hrt/crypto/wipe.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/profile.h"
#include "hrt/store/vault_io.h"

namespace hrt::cli {
namespace {

void wipe_text(const std::string& value) {
    if (!value.empty()) {
        hrt_secure_zero(const_cast<char*>(value.data()), value.size());
    }
}

int fail(CliContext& ctx, ErrorCode code, const std::string& message) {
    ctx.err << "hrt: error: " << message << '\n';
    return static_cast<int>(exit_code_for(code));
}

Result<Profile> parse_profile_flags(const CliArgs& args) {
    if (!args.positionals.empty()) {
        return Result<Profile>::err(ErrorCode::invalid_argument, "unexpected argument");
    }
    const Status required = args.require_flags({"direction", "age", "height-cm", "weight-kg"});
    if (!required.ok()) return Result<Profile>::err(required.error().code, required.error().message);
    const auto direction = parse_direction(*args.find_value("direction"));
    if (!direction.ok()) {
        return Result<Profile>::err(direction.error().code, "direction: " + direction.error().message);
    }
    const auto age = parse_scaled_decimal(*args.find_value("age"), 0, 130);
    if (!age.ok()) return Result<Profile>::err(age.error().code, "age: " + age.error().message);
    const auto height = parse_scaled_decimal(*args.find_value("height-cm"), 1, 2500);
    if (!height.ok()) {
        return Result<Profile>::err(height.error().code, "height-cm: " + height.error().message);
    }
    const auto weight = parse_scaled_decimal(*args.find_value("weight-kg"), 3, 400000);
    if (!weight.ok()) return Result<Profile>::err(weight.error().code, "weight-kg: " + weight.error().message);
    Profile profile{direction.value(), static_cast<std::uint16_t>(age.value()),
                    static_cast<std::uint32_t>(height.value()),
                    static_cast<std::uint32_t>(weight.value())};
    const Status valid = validate_profile(profile);
    if (!valid.ok()) return Result<Profile>::err(valid.error().code, valid.error().message);
    return Result<Profile>::ok(profile);
}

int create_plaintext(CliContext& ctx, const Profile& profile) {
    const auto bytes = make_plaintext_vault_bytes(Vault{profile, {}});
    if (!bytes.ok()) return fail(ctx, bytes.error().code, bytes.error().message);
    const Status written = write_text_file_atomic(ctx.vault_path, bytes.value());
    if (!written.ok()) return fail(ctx, written.error().code, written.error().message);
    ctx.out << "Created vault at " << ctx.vault_path.string() << '\n';
    return 0;
}

int create_own(CliContext& ctx, const Profile& profile, bool openssl_mode) {
    auto password = read_password(std::cin, ctx.out, "New password: ");
    if (!password.ok()) return fail(ctx, password.error().code, password.error().message);
    auto confirm = read_password(std::cin, ctx.out, "Confirm password: ");
    if (!confirm.ok()) {
        wipe_text(password.value());
        return fail(ctx, confirm.error().code, confirm.error().message);
    }
    if (password.value() != confirm.value()) {
        wipe_text(password.value());
        wipe_text(confirm.value());
        return fail(ctx, ErrorCode::invalid_argument, "passwords do not match");
    }
    wipe_text(confirm.value());
    if (password.value().empty()) {
        wipe_text(password.value());
        return fail(ctx, ErrorCode::invalid_argument, "password must not be empty");
    }

    auto duress = read_password(std::cin, ctx.out, "Duress password (leave blank for none): ");
    if (!duress.ok()) {
        wipe_text(password.value());
        return fail(ctx, duress.error().code, duress.error().message);
    }
    std::optional<std::string> duress_value;
    if (!duress.value().empty()) {
        auto duress_confirm = read_password(std::cin, ctx.out, "Confirm duress password: ");
        if (!duress_confirm.ok()) {
            wipe_text(password.value());
            wipe_text(duress.value());
            return fail(ctx, duress_confirm.error().code, duress_confirm.error().message);
        }
        if (duress.value() != duress_confirm.value()) {
            wipe_text(password.value());
            wipe_text(duress.value());
            wipe_text(duress_confirm.value());
            return fail(ctx, ErrorCode::invalid_argument, "duress passwords do not match");
        }
        wipe_text(duress_confirm.value());
        duress_value = duress.value();
    }
    wipe_text(duress.value());

    const auto duress_view =
        duress_value.has_value() ? std::optional<std::string_view>(*duress_value) : std::nullopt;
    const auto bytes = openssl_mode
                           ? make_openssl_vault_bytes(Vault{profile, {}}, password.value(), duress_view)
                           : make_own_vault_bytes(Vault{profile, {}}, password.value(), duress_view);
    wipe_text(password.value());
    if (duress_value.has_value()) wipe_text(*duress_value);
    if (!bytes.ok()) return fail(ctx, bytes.error().code, bytes.error().message);
    const Status written = write_text_file_atomic(ctx.vault_path, bytes.value());
    if (!written.ok()) return fail(ctx, written.error().code, written.error().message);
    ctx.out << "Created vault at " << ctx.vault_path.string() << '\n';
    return 0;
}

}  // namespace

int cmd_key_init(const CliArgs& args, CliContext& ctx) {
    const auto profile = parse_profile_flags(args);
    if (!profile.ok()) return fail(ctx, profile.error().code, profile.error().message);

    std::error_code ec;
    if (std::filesystem::exists(ctx.vault_path, ec)) {
        return fail(ctx, ErrorCode::invalid_argument,
                    "vault already exists at " + ctx.vault_path.string());
    }
    if (ec) {
        return fail(ctx, ErrorCode::io_error, "cannot inspect vault path: " + ctx.vault_path.string());
    }

    ctx.out << "Choose how this vault is protected:\n"
            << "  1) Encrypt with hrt's own AES+RSA hybrid (password required)\n"
            << "  2) Do not encrypt (plaintext on disk)\n"
            << "  3) Encrypt with the system GnuPG post-quantum mode (GnuPG required)\n"
            << "  4) Encrypt with the system OpenSSL mode (OpenSSL required)\n";
    const auto choice = read_line(std::cin, ctx.out, "> ");
    if (!choice.ok()) return fail(ctx, choice.error().code, choice.error().message);

    if (choice.value() == "1") return create_own(ctx, profile.value(), false);
    if (choice.value() == "2") {
        ctx.out << "WARNING: plaintext mode stores your health data unencrypted on disk. "
                   "Anyone with file access can read doses, labs, and journal entries.\n";
        const auto answer = read_line(std::cin, ctx.out, "Type yes to continue: ");
        if (!answer.ok()) return fail(ctx, answer.error().code, answer.error().message);
        if (answer.value() != "yes") {
            ctx.out << "Aborted.\n";
            return static_cast<int>(ExitCode::data);
        }
        return create_plaintext(ctx, profile.value());
    }
    if (choice.value() == "3") {
        const auto fingerprint = read_line(std::cin, ctx.out, "Recipient fingerprint: ");
        if (!fingerprint.ok()) return fail(ctx, fingerprint.error().code, fingerprint.error().message);
        const auto bytes = make_gpg_vault_bytes(Vault{profile.value(), {}}, fingerprint.value());
        if (!bytes.ok()) return fail(ctx, bytes.error().code, bytes.error().message);
        const Status written = write_text_file_atomic(ctx.vault_path, bytes.value());
        if (!written.ok()) return fail(ctx, written.error().code, written.error().message);
        ctx.out << "Created vault at " << ctx.vault_path.string() << '\n';
        return 0;
    }
    if (choice.value() == "4") return create_own(ctx, profile.value(), true);
    return fail(ctx, ErrorCode::invalid_argument, "invalid choice");
}

int cmd_key_migrate(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(ctx, "usage: hrt key migrate --to <own|plaintext|gpg|openssl>");
    }
    const Status required = args.require_flags({"to"});
    if (!required.ok()) return fail(ctx, required.error().code, required.error().message);
    const std::string* to_value = args.find_value("to");
    if (to_value == nullptr) {
        return fail(ctx, ErrorCode::invalid_argument, "missing --to value");
    }
    const std::string to = *to_value;
    StorageMode target_mode = StorageMode::plaintext;
    bool needs_password = false;
    if (to == "own") {
        target_mode = StorageMode::own_aes_rsa;
        needs_password = true;
    } else if (to == "plaintext") {
        target_mode = StorageMode::plaintext;
    } else if (to == "gpg") {
        target_mode = StorageMode::gpg_pqc;
    } else if (to == "openssl") {
        target_mode = StorageMode::openssl;
        needs_password = true;
    } else {
        return fail(ctx, ErrorCode::invalid_argument,
                    "unknown migration target; use own, plaintext, gpg, or openssl");
    }

    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return fail(ctx, session.error().code, session.error().message);
    if (session.value().mode == target_mode) {
        return fail(ctx, ErrorCode::invalid_argument, "vault already uses " + to + " mode");
    }

    SecretText new_password;
    SecretText duress_password;
    bool has_duress = false;
    std::string fingerprint;
    if (needs_password) {
        auto password = read_password(std::cin, ctx.out, "New password: ");
        if (!password.ok()) return fail(ctx, password.error().code, password.error().message);
        new_password = SecretText(password.value());
        wipe_text(password.value());
        auto confirm = read_password(std::cin, ctx.out, "Confirm password: ");
        if (!confirm.ok()) return fail(ctx, confirm.error().code, confirm.error().message);
        const bool mismatch = new_password.view() != confirm.value();
        wipe_text(confirm.value());
        if (mismatch) return fail(ctx, ErrorCode::invalid_argument, "passwords do not match");
        if (new_password.empty()) {
            return fail(ctx, ErrorCode::invalid_argument, "password must not be empty");
        }
        auto duress = read_password(std::cin, ctx.out,
                                    "Duress password (leave blank for none): ");
        if (!duress.ok()) return fail(ctx, duress.error().code, duress.error().message);
        if (!duress.value().empty()) {
            auto duress_confirm = read_password(std::cin, ctx.out, "Confirm duress password: ");
            if (!duress_confirm.ok()) {
                wipe_text(duress.value());
                return fail(ctx, duress_confirm.error().code, duress_confirm.error().message);
            }
            if (duress.value() != duress_confirm.value()) {
                wipe_text(duress.value());
                wipe_text(duress_confirm.value());
                return fail(ctx, ErrorCode::invalid_argument, "duress passwords do not match");
            }
            duress_password = SecretText(duress.value());
            has_duress = true;
            wipe_text(duress_confirm.value());
        }
        wipe_text(duress.value());
    } else if (target_mode == StorageMode::gpg_pqc) {
        auto value = read_line(std::cin, ctx.out, "Recipient fingerprint: ");
        if (!value.ok()) return fail(ctx, value.error().code, value.error().message);
        fingerprint = value.value();
    }

    if (target_mode == StorageMode::plaintext) {
        ctx.out << "WARNING: plaintext mode stores your health data unencrypted on disk.\n";
    }
    const auto answer = read_line(std::cin, ctx.out, "Type yes to migrate to " + to + ": ");
    if (!answer.ok()) return fail(ctx, answer.error().code, answer.error().message);
    if (answer.value() != "yes") {
        ctx.out << "Aborted.\n";
        return static_cast<int>(ExitCode::data);
    }

    const auto duress_view =
        has_duress ? std::optional<std::string_view>(duress_password.view()) : std::nullopt;
    std::string new_bytes;
    if (target_mode == StorageMode::plaintext) {
        const auto built = make_plaintext_vault_bytes(session.value().vault);
        if (!built.ok()) return fail(ctx, built.error().code, built.error().message);
        new_bytes = built.value();
    } else if (target_mode == StorageMode::own_aes_rsa) {
        const auto built =
            make_own_vault_bytes(session.value().vault, new_password.view(), duress_view);
        if (!built.ok()) return fail(ctx, built.error().code, built.error().message);
        new_bytes = built.value();
    } else if (target_mode == StorageMode::gpg_pqc) {
        const auto built = make_gpg_vault_bytes(session.value().vault, fingerprint);
        if (!built.ok()) return fail(ctx, built.error().code, built.error().message);
        new_bytes = built.value();
    } else {
        const auto built = make_openssl_vault_bytes(session.value().vault, new_password.view(),
                                                    duress_view);
        if (!built.ok()) return fail(ctx, built.error().code, built.error().message);
        new_bytes = built.value();
    }

    const std::filesystem::path temp_path = ctx.vault_path.string() + ".tmp.migrate";
    const Status temp_written = write_text_file_atomic(temp_path, new_bytes);
    if (!temp_written.ok()) return fail(ctx, temp_written.error().code, temp_written.error().message);
    const auto verify_provider = [&](std::string_view) -> Result<std::string> {
        if (needs_password) return Result<std::string>::ok(std::string(new_password.view()));
        return Result<std::string>::err(ErrorCode::internal, "unexpected password prompt");
    };
    const auto verified = open_vault_session(temp_path, all_drugs(), verify_provider);
    if (!verified.ok() || verified.value().mode != target_mode ||
        !(verified.value().vault == session.value().vault)) {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
        return fail(ctx, ErrorCode::corrupt_data,
                    "migration verification failed; original vault unchanged");
    }
    const auto old_bytes = read_text_file(ctx.vault_path);
    if (!old_bytes.ok()) {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
        return fail(ctx, old_bytes.error().code, old_bytes.error().message);
    }
    const std::filesystem::path backup_path = ctx.vault_path.string() + ".bak";
    bool write_backup = true;
    if (session.value().mode == StorageMode::plaintext && target_mode != StorageMode::plaintext) {
        const auto backup_answer = read_line(
            std::cin, ctx.out,
            "Backup unencrypted vault to " + backup_path.string() + "? Type yes to confirm: ");
        if (!backup_answer.ok()) {
            std::error_code ec;
            std::filesystem::remove(temp_path, ec);
            return fail(ctx, backup_answer.error().code, backup_answer.error().message);
        }
        write_backup = backup_answer.value() == "yes";
        if (!write_backup) ctx.out << "Backup skipped.\n";
    }
    if (write_backup) {
        const Status backup_written = write_text_file_atomic(backup_path, old_bytes.value());
        if (!backup_written.ok()) {
            std::error_code ec;
            std::filesystem::remove(temp_path, ec);
            return fail(ctx, backup_written.error().code, backup_written.error().message);
        }
    }
    const Status replaced = write_text_file_atomic(ctx.vault_path, new_bytes);
    if (!replaced.ok()) {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
        return fail(ctx, replaced.error().code, replaced.error().message);
    }
    std::error_code ec;
    std::filesystem::remove(temp_path, ec);
    ctx.out << "Migrated vault to " << to << " at " << ctx.vault_path.string() << '\n';
    return 0;
}

}  // namespace hrt::cli
