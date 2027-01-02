#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "hrt/base/result.h"
#include "hrt/crypto/wipe.h"
#include "hrt/crypto/wipe_file.h"
#include "hrt/drugs/catalog.h"
#include "hrt/store/gpg_backend.h"
#include "hrt/store/openssl_backend.h"
#include "hrt/store/own_envelope.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"
#include "hrt/store/vault_io.h"
#include "hrt/store/vault_store.h"
#include "hrt/app/vault_service.h"

namespace hrt {

class SecretText {
public:
    SecretText() = default;
    explicit SecretText(std::string value) : value_(std::move(value)) {}
    SecretText(const SecretText& other) : value_(other.value_) {}
    SecretText& operator=(const SecretText& other) {
        if (this != &other) {
            wipe();
            value_ = other.value_;
        }
        return *this;
    }
    SecretText(SecretText&& other) noexcept : value_(std::move(other.value_)) {
        other.wipe();
    }
    SecretText& operator=(SecretText&& other) noexcept {
        if (this != &other) {
            wipe();
            value_ = std::move(other.value_);
            other.wipe();
        }
        return *this;
    }
    ~SecretText() { wipe(); }

    const std::string& value() const noexcept { return value_; }
    std::string_view view() const noexcept { return value_; }
    bool empty() const noexcept { return value_.empty(); }
    void clear() { wipe(); }

private:
    void wipe() noexcept {
        if (!value_.empty()) hrt_secure_zero(value_.data(), value_.size());
        value_.clear();
    }
    std::string value_;
};

struct VaultSession {
    std::filesystem::path path;
    StorageMode mode{StorageMode::plaintext};
    Vault vault;
    SecretText password;
    bool has_private_key{false};
    hrt_rsa_private_key private_key{};
    bool has_metadata{false};
    OwnMetadata metadata{};
    bool has_openssl_metadata{false};
    OpenSslMetadata openssl_metadata{};
    bool has_gpg_metadata{false};
    GpgMetadata gpg_metadata{};

    VaultSession() = default;
    VaultSession(const VaultSession& other) = default;
    VaultSession& operator=(const VaultSession& other) {
        if (this != &other) {
            secure_clear();
            path = other.path;
            mode = other.mode;
            vault = other.vault;
            password = other.password;
            has_private_key = other.has_private_key;
            private_key = other.private_key;
            has_metadata = other.has_metadata;
            metadata = other.metadata;
            has_openssl_metadata = other.has_openssl_metadata;
            openssl_metadata = other.openssl_metadata;
            has_gpg_metadata = other.has_gpg_metadata;
            gpg_metadata = other.gpg_metadata;
        }
        return *this;
    }
    ~VaultSession() { secure_clear(); }

private:
    void secure_clear() noexcept {
        hrt_secure_zero(&private_key, sizeof private_key);
        has_private_key = false;
    }
};

using PasswordProvider = std::function<Result<std::string>(std::string_view)>;

namespace vault_session_detail {

inline bool catalog_contains(std::span<const DrugSpec* const> catalog, std::string_view id) {
    for (const DrugSpec* spec : catalog) {
        if (spec != nullptr && spec->id == id) return true;
    }
    return false;
}

inline Result<void> validate_catalog_references(const Vault& vault,
                                                std::span<const DrugSpec* const> catalog) {
    for (const DoseEvent& dose : vault.doses) {
        if (!catalog_contains(catalog, dose.drug_id)) {
            return Result<void>::err(ErrorCode::not_found,
                                     "dose " + std::to_string(dose.id) + " references unknown drug " +
                                         dose.drug_id);
        }
    }
    return Result<void>::success();
}

struct WipeProviderString {
    std::string* value{nullptr};
    ~WipeProviderString() {
        if (value != nullptr && !value->empty()) hrt_secure_zero(value->data(), value->size());
    }
};

}  // namespace vault_session_detail

inline Result<VaultSession> open_vault_session(const std::filesystem::path& path,
                                               std::span<const DrugSpec* const> catalog,
                                               const PasswordProvider& provider) {
    const auto raw = read_text_file(path);
    if (!raw.ok()) return Result<VaultSession>::err(raw.error().code, raw.error().message);
    const auto mode_res = detect_vault_mode(raw.value());
    if (!mode_res.ok()) return Result<VaultSession>::err(mode_res.error().code, mode_res.error().message);
    const StorageMode mode = mode_res.value();

    VaultSession session;
    session.path = path;
    session.mode = mode;

    if (mode == StorageMode::plaintext) {
        const auto decoded = decode_vault(raw.value());
        if (!decoded.ok()) return Result<VaultSession>::err(decoded.error().code, decoded.error().message);
        const auto refs = vault_session_detail::validate_catalog_references(decoded.value(), catalog);
        if (!refs.ok()) return Result<VaultSession>::err(refs.error().code, refs.error().message);
        session.vault = decoded.value();
        return Result<VaultSession>::ok(std::move(session));
    }
    if (mode == StorageMode::own_aes_rsa) {
        if (!provider) {
            return Result<VaultSession>::err(ErrorCode::invalid_argument, "password provider required");
        }
        auto password = provider("Vault password: ");
        if (!password.ok()) return Result<VaultSession>::err(password.error().code, password.error().message);
        vault_session_detail::WipeProviderString password_guard{&password.value()};
        const OwnOpenResult opened = open_own_envelope(raw.value(), password.value());
        if (opened.status == OwnOpenStatus::duress) {
            const auto wiped = wipe_vault_store(path);
            if (!wiped.ok()) {
                return Result<VaultSession>::err(ErrorCode::corrupt_data,
                                                 "vault unlock failed; wipe incomplete, remove vault files manually");
            }
            return Result<VaultSession>::err(ErrorCode::corrupt_data, "vault unlock failed");
        }
        if (opened.status == OwnOpenStatus::wrong_password) {
            return Result<VaultSession>::err(ErrorCode::corrupt_data, "vault unlock failed");
        }
        if (opened.status != OwnOpenStatus::opened) {
            return Result<VaultSession>::err(ErrorCode::corrupt_data,
                                             "vault data is corrupt or could not be unlocked");
        }
        const auto refs = vault_session_detail::validate_catalog_references(opened.vault, catalog);
        if (!refs.ok()) return Result<VaultSession>::err(refs.error().code, refs.error().message);
        session.vault = opened.vault;
        session.password = SecretText(password.value());
        session.has_private_key = opened.has_private_key;
        session.private_key = opened.private_key;
        session.has_metadata = opened.has_metadata;
        session.metadata = opened.metadata;
        return Result<VaultSession>::ok(std::move(session));
    }
    if (mode == StorageMode::openssl) {
        if (!provider) {
            return Result<VaultSession>::err(ErrorCode::invalid_argument, "password provider required");
        }
        auto password = provider("Vault password: ");
        if (!password.ok()) return Result<VaultSession>::err(password.error().code, password.error().message);
        vault_session_detail::WipeProviderString password_guard{&password.value()};
        const auto opened = open_openssl_envelope(raw.value(), password.value());
        if (!opened.ok()) return Result<VaultSession>::err(opened.error().code, opened.error().message);
        if (opened.value().status == OpenSslOpenStatus::duress) {
            const auto wiped = wipe_vault_store(path);
            if (!wiped.ok()) {
                return Result<VaultSession>::err(ErrorCode::corrupt_data,
                                                 "vault unlock failed; wipe incomplete, remove vault files manually");
            }
            return Result<VaultSession>::err(ErrorCode::corrupt_data, "vault unlock failed");
        }
        if (opened.value().status == OpenSslOpenStatus::wrong_password) {
            return Result<VaultSession>::err(ErrorCode::corrupt_data, "vault unlock failed");
        }
        if (opened.value().status != OpenSslOpenStatus::opened) {
            return Result<VaultSession>::err(ErrorCode::corrupt_data,
                                             "vault data is corrupt or could not be unlocked");
        }
        const auto refs =
            vault_session_detail::validate_catalog_references(opened.value().vault, catalog);
        if (!refs.ok()) return Result<VaultSession>::err(refs.error().code, refs.error().message);
        session.vault = opened.value().vault;
        session.password = SecretText(password.value());
        session.has_openssl_metadata = opened.value().has_metadata;
        session.openssl_metadata = opened.value().metadata;
        return Result<VaultSession>::ok(std::move(session));
    }
    if (mode == StorageMode::gpg_pqc) {
        const auto opened = open_gpg_envelope(raw.value());
        if (!opened.ok()) return Result<VaultSession>::err(opened.error().code, opened.error().message);
        if (opened.value().status != GpgOpenStatus::opened) {
            return Result<VaultSession>::err(ErrorCode::corrupt_data,
                                             "vault data is corrupt or could not be unlocked");
        }
        const auto refs =
            vault_session_detail::validate_catalog_references(opened.value().vault, catalog);
        if (!refs.ok()) return Result<VaultSession>::err(refs.error().code, refs.error().message);
        session.vault = opened.value().vault;
        session.has_gpg_metadata = opened.value().has_metadata;
        session.gpg_metadata = opened.value().metadata;
        return Result<VaultSession>::ok(std::move(session));
    }
    return Result<VaultSession>::err(ErrorCode::unsupported,
                                     "this vault storage mode is not available yet");
}

inline Status save_vault_session(VaultSession& session) {
    if (session.mode == StorageMode::plaintext) {
        return save_vault_file(session.path, session.vault);
    }
    if (session.mode == StorageMode::own_aes_rsa) {
        if (!session.has_metadata || !session.has_private_key) {
            return Status::err(ErrorCode::invalid_argument,
                               "opened vault has no reseal key material");
        }
        const auto sealed = reseal_own_vault_with_metadata(session.vault, session.metadata,
                                                           session.private_key,
                                                           session.password.view());
        if (!sealed.ok()) return Status::err(sealed.error().code, sealed.error().message);
        const Status written = write_bytes_atomic(session.path, sealed.value());
        if (!written.ok()) return written;
        const auto container = decode_sealed_container(sealed.value());
        if (container.ok()) {
            const auto meta = decode_own_metadata(container.value().metadata);
            if (meta.ok()) {
                session.metadata = meta.value();
                session.has_metadata = true;
            }
        }
        return Status::ok(std::monostate{});
    }
    if (session.mode == StorageMode::openssl) {
        if (!session.has_openssl_metadata) {
            return Status::err(ErrorCode::invalid_argument, "opened vault has no reseal metadata");
        }
        const auto sealed = seal_openssl_vault_with_metadata(
            session.vault, session.openssl_metadata, session.password.view());
        if (!sealed.ok()) return Status::err(sealed.error().code, sealed.error().message);
        return write_bytes_atomic(session.path, sealed.value());
    }
    if (session.mode == StorageMode::gpg_pqc) {
        if (!session.has_gpg_metadata) {
            return Status::err(ErrorCode::invalid_argument, "opened vault has no reseal metadata");
        }
        const auto sealed = seal_gpg_vault_with_metadata(session.vault, session.gpg_metadata);
        if (!sealed.ok()) return Status::err(sealed.error().code, sealed.error().message);
        return write_bytes_atomic(session.path, sealed.value());
    }
    return Status::err(ErrorCode::unsupported, "this vault storage mode is not available yet");
}

}  // namespace hrt
