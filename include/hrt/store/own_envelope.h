#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/crypto/aes_gcm.h"
#include "hrt/crypto/endian.h"
#include "hrt/crypto/hmac.h"
#include "hrt/crypto/pbkdf2.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/rsa_key.h"
#include "hrt/crypto/rsa_oaep.h"
#include "hrt/crypto/status.h"
#include "hrt/store/own_slots.h"
#include "hrt/store/own_detail.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/secret_buffer.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"

namespace hrt {

enum class OwnOpenStatus { opened, duress, wrong_password, corrupt };

struct OwnOpenResult {
    OwnOpenStatus status{OwnOpenStatus::corrupt};
    Vault vault;
    bool has_private_key{false};
    hrt_rsa_private_key private_key{};
    bool has_metadata{false};
    OwnMetadata metadata{};

    OwnOpenResult() = default;
    OwnOpenResult(const OwnOpenResult& other)
        : status(other.status), vault(other.vault), has_private_key(other.has_private_key),
          private_key(other.private_key), has_metadata(other.has_metadata), metadata(other.metadata) {}
    OwnOpenResult& operator=(const OwnOpenResult& other) {
        if (this != &other) {
            hrt_secure_zero(&private_key, sizeof private_key);
            status = other.status;
            vault = other.vault;
            has_private_key = other.has_private_key;
            private_key = other.private_key;
            has_metadata = other.has_metadata;
            metadata = other.metadata;
        }
        return *this;
    }
    OwnOpenResult(OwnOpenResult&& other) noexcept : OwnOpenResult(other) {}
    OwnOpenResult& operator=(OwnOpenResult&& other) noexcept {
        if (this != &other) {
            *this = other;
            hrt_secure_zero(&other.private_key, sizeof other.private_key);
            other.has_private_key = false;
        }
        return *this;
    }
    ~OwnOpenResult() { hrt_secure_zero(&private_key, sizeof private_key); }
};



inline Result<std::string> seal_own_vault_with_key(
    const Vault& vault, const hrt_rsa_private_key& private_key, std::string_view password,
    std::optional<std::string_view> duress_password) {
    using namespace own_detail;
    if (password.empty()) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "vault password must not be empty");
    }
    if (duress_password.has_value()) {
        if (duress_password->empty() || *duress_password == password) {
            return Result<std::string>::err(ErrorCode::invalid_argument,
                                            "duress password must be non-empty and distinct");
        }
    }
    if (hrt_rsa_validate_private(&private_key) != HRT_CRYPTO_OK) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "invalid RSA private key");
    }
    const auto encoded = encode_vault(vault);
    if (!encoded.ok()) return Result<std::string>::err(encoded.error().code, encoded.error().message);
    std::string json = encoded.value();

    OwnMetadata meta{};
    std::memcpy(meta.n.data(), private_key.n, sizeof private_key.n);
    meta.e = private_key.e;
    meta.iterations = kOwnPbkdf2Iterations;
    if (!fill_random(meta.salt.data(), meta.salt.size()) ||
        !fill_random(meta.payload_nonce.data(), meta.payload_nonce.size()) ||
        !fill_random(meta.private_key_nonce.data(), meta.private_key_nonce.size())) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "random generator failed");
    }
    for (OwnSlot& slot : meta.slots) {
        if (!fill_random(slot)) {
            hrt_secure_zero(json.data(), json.size());
            return Result<std::string>::err(ErrorCode::internal, "random generator failed");
        }
    }

    SecretArray<32> base_key;
    SecretArray<32> private_key_key;
    SecretArray<32> dek;
    SecretArray<32> seed;
    if (hrt_pbkdf2_hmac_sha256(base_key.data(), reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), meta.salt.data(), meta.salt.size(), meta.iterations,
                               32) != HRT_CRYPTO_OK ||
        derive_private_key_key(private_key_key.data(), base_key.data()) != HRT_CRYPTO_OK ||
        !fill_random(dek.data(), dek.size()) || !fill_random(seed.data(), seed.size())) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "crypto primitive failed");
    }

    SecretArray<kPrivateBlobBytes> private_blob;
    serialize_private_key(private_key, reinterpret_cast<std::array<std::uint8_t, kPrivateBlobBytes>&>(
                                            private_blob));
    std::uint8_t private_aad[kPrivateAadBytes] = {};
    std::memcpy(private_aad, kPrivateAadLabel, kPrivateAadBytes);
    if (hrt_aes256_gcm_encrypt(private_key_key.data(), meta.private_key_nonce.data(), private_aad,
                               sizeof private_aad, private_blob.data(), private_blob.size(),
                               meta.private_key_ciphertext.data(), meta.private_key_tag.data()) !=
        HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "private key encryption failed");
    }

    const hrt_rsa_public_key pub = public_from_metadata(meta);
    if (hrt_rsa_oaep_encrypt(&pub, dek.data(), dek.size(), seed.data(),
                             meta.wrapped_dek.data()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "DEK wrap failed");
    }

    std::array<std::uint8_t, kOwnMetadataSize> meta_zero{};
    encode_metadata_without_slots(meta_zero, meta);
    const auto header = make_sealed_header(StorageMode::own_aes_rsa, kOwnMetadataSize);
    std::vector<std::uint8_t> payload_aad;
    payload_aad.reserve(header.size() + meta_zero.size());
    payload_aad.insert(payload_aad.end(), header.begin(), header.end());
    payload_aad.insert(payload_aad.end(), meta_zero.begin(), meta_zero.end());

    std::vector<std::uint8_t> ciphertext(json.size() + 16);
    const auto* json_bytes = reinterpret_cast<const std::uint8_t*>(json.data());
    if (hrt_aes256_gcm_encrypt(dek.data(), meta.payload_nonce.data(), payload_aad.data(),
                               payload_aad.size(), json_bytes, json.size(), ciphertext.data(),
                               ciphertext.data() + json.size()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "payload encryption failed");
    }
    hrt_secure_zero(json.data(), json.size());

    std::array<std::uint8_t, 32> auth_tag{};
    if (!compute_auth_tag(auth_tag, private_key_key.data(), header, meta_zero, ciphertext)) {
        return Result<std::string>::err(ErrorCode::internal, "payload authentication failed");
    }
    SecretArray<kTokenBytes> real_token;
    std::memcpy(real_token.data(), "HRT1REAL", 8);
    std::memcpy(real_token.data() + 8, auth_tag.data(), auth_tag.size());
    if (!encrypt_slot(base_key.data(), 0, reinterpret_cast<const std::array<std::uint8_t, kTokenBytes>&>(
                                                real_token),
                      meta.slots[0])) {
        return Result<std::string>::err(ErrorCode::internal, "slot encryption failed");
    }
    if (duress_password.has_value()) {
        SecretArray<32> duress_base;
        SecretArray<kTokenBytes> duress_token;
        std::memcpy(duress_token.data(), "HRT1WIPE", 8);
        if (hrt_pbkdf2_hmac_sha256(duress_base.data(),
                                   reinterpret_cast<const std::uint8_t*>(duress_password->data()),
                                   duress_password->size(), meta.salt.data(), meta.salt.size(),
                                   meta.iterations, 32) != HRT_CRYPTO_OK ||
            !encrypt_slot(duress_base.data(), 1,
                          reinterpret_cast<const std::array<std::uint8_t, kTokenBytes>&>(duress_token),
                          meta.slots[1])) {
            return Result<std::string>::err(ErrorCode::internal, "duress slot encryption failed");
        }
    }

    std::array<std::uint8_t, kOwnMetadataSize> metadata_bytes{};
    encode_own_metadata(meta, metadata_bytes);
    const std::vector<std::uint8_t> metadata(metadata_bytes.begin(), metadata_bytes.end());
    return encode_sealed_container(StorageMode::own_aes_rsa, metadata, ciphertext);
}

inline OwnOpenResult open_own_envelope(std::string_view bytes, std::string_view password) {
    using namespace own_detail;
    OwnOpenResult result{};
    const auto container_res = decode_sealed_container(bytes);
    if (!container_res.ok() || container_res.value().mode != StorageMode::own_aes_rsa) {
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    const SealedContainer& container = container_res.value();
    const auto meta_res = decode_own_metadata(container.metadata);
    if (!meta_res.ok()) {
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    const OwnMetadata& meta = meta_res.value();
    if (password.empty()) {
        result.status = OwnOpenStatus::wrong_password;
        return result;
    }

    SecretArray<32> base_key;
    SecretArray<32> private_key_key;
    if (hrt_pbkdf2_hmac_sha256(base_key.data(), reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), meta.salt.data(), meta.salt.size(), meta.iterations,
                               32) != HRT_CRYPTO_OK ||
        derive_private_key_key(private_key_key.data(), base_key.data()) != HRT_CRYPTO_OK) {
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    bool real_found = false;
    bool duress_found = false;
    bool bad_token = false;
    std::array<std::uint8_t, 32> stored_auth{};
    for (std::size_t i = 0; i < kOwnSlotCount; ++i) {
        std::uint8_t slot_key[32] = {};
        std::uint8_t aad[kSlotAadBytes + 1] = {};
        if (derive_slot_key(slot_key, base_key.data(), static_cast<std::uint8_t>(i)) !=
            HRT_CRYPTO_OK) {
            result.status = OwnOpenStatus::corrupt;
            return result;
        }
        make_slot_aad(aad, static_cast<std::uint8_t>(i));
        SecretArray<kTokenBytes> token;
        const hrt_status dec = hrt_aes256_gcm_decrypt(
            slot_key, meta.slots[i].nonce.data(), aad, sizeof aad,
            meta.slots[i].ciphertext.data(), meta.slots[i].ciphertext.size(), token.data(),
            meta.slots[i].tag.data());
        hrt_secure_zero(slot_key, sizeof slot_key);
        if (dec != HRT_CRYPTO_OK) continue;
        static constexpr std::uint8_t kReal[8] = {'H', 'R', 'T', '1', 'R', 'E', 'A', 'L'};
        static constexpr std::uint8_t kWipe[8] = {'H', 'R', 'T', '1', 'W', 'I', 'P', 'E'};
        if (hrt_ct_equal(token.data(), kReal, 8) == 1) {
            if (real_found) { bad_token = true; break; }
            std::memcpy(stored_auth.data(), token.data() + 8, stored_auth.size());
            real_found = true;
        } else if (hrt_ct_equal(token.data(), kWipe, 8) == 1) {
            if (!is_all_zero(token.data() + 8, 32) || duress_found) { bad_token = true; break; }
            duress_found = true;
        } else {
            bad_token = true;
            break;
        }
    }
    if (bad_token || (real_found && duress_found)) {
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    if (duress_found) {
        result.status = OwnOpenStatus::duress;
        return result;
    }
    if (!real_found) {
        result.status = OwnOpenStatus::wrong_password;
        return result;
    }

    std::array<std::uint8_t, kOwnMetadataSize> meta_zero{};
    encode_metadata_without_slots(meta_zero, meta);
    const auto header = make_sealed_header(StorageMode::own_aes_rsa, kOwnMetadataSize);
    std::array<std::uint8_t, 32> expected_auth{};
    if (!compute_auth_tag(expected_auth, private_key_key.data(), header, meta_zero,
                          container.ciphertext) ||
        hrt_ct_equal(stored_auth.data(), expected_auth.data(), stored_auth.size()) != 1) {
        result.status = OwnOpenStatus::corrupt;
        return result;
    }

    std::uint8_t private_aad[kPrivateAadBytes] = {};
    std::memcpy(private_aad, kPrivateAadLabel, kPrivateAadBytes);
    std::array<std::uint8_t, kPrivateBlobBytes> private_blob{};
    if (hrt_aes256_gcm_decrypt(private_key_key.data(), meta.private_key_nonce.data(), private_aad,
                               sizeof private_aad, meta.private_key_ciphertext.data(),
                               meta.private_key_ciphertext.size(), private_blob.data(),
                               meta.private_key_tag.data()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(private_blob.data(), private_blob.size());
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    hrt_rsa_private_key priv{};
    deserialize_private_key(private_blob, priv);
    hrt_secure_zero(private_blob.data(), private_blob.size());
    if (hrt_rsa_validate_private(&priv) != HRT_CRYPTO_OK || priv.e != meta.e ||
        hrt_ct_equal(priv.n, meta.n.data(), sizeof priv.n) != 1) {
        hrt_secure_zero(&priv, sizeof priv);
        result.status = OwnOpenStatus::corrupt;
        return result;
    }

    SecretArray<32> dek;
    std::size_t dek_len = 0;
    if (hrt_rsa_oaep_decrypt(&priv, meta.wrapped_dek.data(), dek.data(), dek.size(), &dek_len) !=
            HRT_CRYPTO_OK ||
        dek_len != dek.size()) {
        hrt_secure_zero(&priv, sizeof priv);
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    if (container.ciphertext.size() < 16) {
        hrt_secure_zero(&priv, sizeof priv);
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    const std::size_t ct_len = container.ciphertext.size() - 16;
    const std::uint8_t* tag = container.ciphertext.data() + ct_len;
    std::vector<std::uint8_t> plain(ct_len);
    std::vector<std::uint8_t> payload_aad;
    payload_aad.reserve(header.size() + meta_zero.size());
    payload_aad.insert(payload_aad.end(), header.begin(), header.end());
    payload_aad.insert(payload_aad.end(), meta_zero.begin(), meta_zero.end());
    if (hrt_aes256_gcm_decrypt(dek.data(), meta.payload_nonce.data(), payload_aad.data(),
                               payload_aad.size(), container.ciphertext.data(), ct_len, plain.data(),
                               tag) != HRT_CRYPTO_OK) {
        hrt_secure_zero(&priv, sizeof priv);
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    std::string plaintext(reinterpret_cast<const char*>(plain.data()), plain.size());
    hrt_secure_zero(plain.data(), plain.size());
    const auto vault_res = decode_vault(plaintext);
    hrt_secure_zero(plaintext.data(), plaintext.size());
    if (!vault_res.ok()) {
        hrt_secure_zero(&priv, sizeof priv);
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    result.status = OwnOpenStatus::opened;
    result.vault = vault_res.value();
    result.has_private_key = true;
    result.private_key = priv;
    result.has_metadata = true;
    result.metadata = meta;
    hrt_secure_zero(&priv, sizeof priv);
    return result;
}

inline Result<std::string> reseal_own_vault_with_metadata(
    const Vault& vault, const OwnMetadata& metadata, const hrt_rsa_private_key& private_key,
    std::string_view password) {
    using namespace own_detail;
    if (password.empty()) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "vault password must not be empty");
    }
    if (hrt_rsa_validate_private(&private_key) != HRT_CRYPTO_OK) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "invalid RSA private key");
    }
    std::array<std::uint8_t, kOwnMetadataSize> original{};
    encode_own_metadata(metadata, original);
    const auto checked = decode_own_metadata(original);
    if (!checked.ok()) return Result<std::string>::err(checked.error().code, checked.error().message);
    if (private_key.e != metadata.e ||
        hrt_ct_equal(private_key.n, metadata.n.data(), sizeof private_key.n) != 1) {
        return Result<std::string>::err(ErrorCode::invalid_argument,
                                        "private key does not match vault metadata");
    }
    const auto encoded = encode_vault(vault);
    if (!encoded.ok()) return Result<std::string>::err(encoded.error().code, encoded.error().message);
    std::string json = encoded.value();

    OwnMetadata next = metadata;
    if (!fill_random(next.payload_nonce.data(), next.payload_nonce.size()) ||
        !fill_random(next.private_key_nonce.data(), next.private_key_nonce.size())) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "random generator failed");
    }
    SecretArray<32> base_key;
    SecretArray<32> private_key_key;
    SecretArray<32> dek;
    SecretArray<32> seed;
    if (hrt_pbkdf2_hmac_sha256(base_key.data(), reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), next.salt.data(), next.salt.size(),
                               next.iterations, 32) != HRT_CRYPTO_OK ||
        derive_private_key_key(private_key_key.data(), base_key.data()) != HRT_CRYPTO_OK ||
        !fill_random(dek.data(), dek.size()) || !fill_random(seed.data(), seed.size()) ||
        !fill_random(next.slots[0].nonce.data(), next.slots[0].nonce.size())) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "crypto primitive failed");
    }
    SecretArray<kPrivateBlobBytes> private_blob;
    serialize_private_key(private_key, reinterpret_cast<std::array<std::uint8_t, kPrivateBlobBytes>&>(
                                            private_blob));
    std::uint8_t private_aad[kPrivateAadBytes] = {};
    std::memcpy(private_aad, kPrivateAadLabel, kPrivateAadBytes);
    if (hrt_aes256_gcm_encrypt(private_key_key.data(), next.private_key_nonce.data(), private_aad,
                               sizeof private_aad, private_blob.data(), private_blob.size(),
                               next.private_key_ciphertext.data(), next.private_key_tag.data()) !=
        HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "private key encryption failed");
    }
    const hrt_rsa_public_key pub = public_from_metadata(next);
    if (hrt_rsa_oaep_encrypt(&pub, dek.data(), dek.size(), seed.data(),
                             next.wrapped_dek.data()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "DEK wrap failed");
    }
    std::array<std::uint8_t, kOwnMetadataSize> meta_zero{};
    encode_metadata_without_slots(meta_zero, next);
    const auto header = make_sealed_header(StorageMode::own_aes_rsa, kOwnMetadataSize);
    std::vector<std::uint8_t> payload_aad;
    payload_aad.reserve(header.size() + meta_zero.size());
    payload_aad.insert(payload_aad.end(), header.begin(), header.end());
    payload_aad.insert(payload_aad.end(), meta_zero.begin(), meta_zero.end());
    std::vector<std::uint8_t> ciphertext(json.size() + 16);
    const auto* json_bytes = reinterpret_cast<const std::uint8_t*>(json.data());
    if (hrt_aes256_gcm_encrypt(dek.data(), next.payload_nonce.data(), payload_aad.data(),
                               payload_aad.size(), json_bytes, json.size(), ciphertext.data(),
                               ciphertext.data() + json.size()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "payload encryption failed");
    }
    hrt_secure_zero(json.data(), json.size());
    std::array<std::uint8_t, 32> auth_tag{};
    if (!compute_auth_tag(auth_tag, private_key_key.data(), header, meta_zero, ciphertext)) {
        return Result<std::string>::err(ErrorCode::internal, "payload authentication failed");
    }
    SecretArray<kTokenBytes> real_token;
    std::memcpy(real_token.data(), "HRT1REAL", 8);
    std::memcpy(real_token.data() + 8, auth_tag.data(), auth_tag.size());
    if (!encrypt_slot(base_key.data(), 0,
                      reinterpret_cast<const std::array<std::uint8_t, kTokenBytes>&>(real_token),
                      next.slots[0])) {
        return Result<std::string>::err(ErrorCode::internal, "slot encryption failed");
    }
    std::array<std::uint8_t, kOwnMetadataSize> metadata_bytes{};
    encode_own_metadata(next, metadata_bytes);
    const std::vector<std::uint8_t> metadata_out(metadata_bytes.begin(), metadata_bytes.end());
    return encode_sealed_container(StorageMode::own_aes_rsa, metadata_out, ciphertext);
}

}  // namespace hrt
