#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "hrt/base/result.h"
#include "hrt/crypto/rsa_keygen.h"
#include "hrt/crypto/wipe.h"
#include "hrt/store/gpg_backend.h"
#include "hrt/store/openssl_backend.h"
#include "hrt/store/own_envelope.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"

namespace hrt {

inline Result<std::string> make_plaintext_vault_bytes(const Vault& vault) {
    return encode_vault(vault);
}

inline Result<std::string> make_own_vault_bytes(
    const Vault& vault, std::string_view password,
    std::optional<std::string_view> duress_password = std::nullopt) {
    hrt_rsa_private_key key{};
    if (hrt_rsa_generate(&key) != HRT_CRYPTO_OK) {
        hrt_secure_zero(&key, sizeof key);
        return Result<std::string>::err(ErrorCode::internal, "RSA key generation failed");
    }
    const auto sealed = seal_own_vault_with_key(vault, key, password, duress_password);
    hrt_secure_zero(&key, sizeof key);
    return sealed;
}

inline Result<std::string> make_openssl_vault_bytes(
    const Vault& vault, std::string_view password,
    std::optional<std::string_view> duress_password = std::nullopt) {
    return create_openssl_vault_bytes(vault, password, duress_password);
}

inline Result<std::string> make_gpg_vault_bytes(const Vault& vault,
                                                std::string_view fingerprint) {
    return create_gpg_vault_bytes(vault, fingerprint);
}

}  // namespace hrt
