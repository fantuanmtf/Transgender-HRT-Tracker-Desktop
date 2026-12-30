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
};

namespace own_detail {

inline constexpr char kSlotKeyLabel[] = "HRTV1-SLOTKEY";
inline constexpr char kSlotAadLabel[] = "HRTV1-SLOT";
inline constexpr char kPrivateAadLabel[] = "HRTV1-PRIVKEY";
inline constexpr std::size_t kSlotKeyLabelBytes = 13;
inline constexpr std::size_t kSlotAadBytes = 10;
inline constexpr std::size_t kPrivateAadBytes = 13;
inline constexpr std::size_t kTokenBytes = 40;
inline constexpr std::size_t kPrivateBlobBytes = 1540;

inline bool fill_random(std::uint8_t* data, std::size_t len) {
    return hrt_rng_bytes(data, len) == HRT_CRYPTO_OK;
}

inline void fill_random(OwnSlot& slot) {
    (void)fill_random(slot.nonce.data(), slot.nonce.size());
    (void)fill_random(slot.ciphertext.data(), slot.ciphertext.size());
    (void)fill_random(slot.tag.data(), slot.tag.size());
}

inline hrt_status derive_slot_key(std::uint8_t out[32], const std::uint8_t base[32],
                                  std::uint8_t index) {
    std::uint8_t data[kSlotKeyLabelBytes + 1] = {};
    std::memcpy(data, kSlotKeyLabel, kSlotKeyLabelBytes);
    data[kSlotKeyLabelBytes] = index;
    return hrt_hmac_sha256(out, base, 32, data, sizeof data);
}

inline void make_slot_aad(std::uint8_t out[kSlotAadBytes + 1], std::uint8_t index) {
    std::memcpy(out, kSlotAadLabel, kSlotAadBytes);
    out[kSlotAadBytes] = index;
}

inline void serialize_private_key(const hrt_rsa_private_key& priv, std::uint8_t* out) {
    std::memcpy(out, priv.n, sizeof priv.n);
    hrt_store_be32(out + 512, priv.e);
    std::memcpy(out + 516, priv.d, sizeof priv.d);
    std::memcpy(out + 1028, priv.p, sizeof priv.p);
    std::memcpy(out + 1284, priv.q, sizeof priv.q);
}

inline void deserialize_private_key(const std::array<std::uint8_t, kPrivateBlobBytes>& in,
                                    hrt_rsa_private_key& priv) {
    std::memcpy(priv.n, in.data(), sizeof priv.n);
    priv.e = hrt_load_be32(in.data() + 512);
    std::memcpy(priv.d, in.data() + 516, sizeof priv.d);
    std::memcpy(priv.p, in.data() + 1028, sizeof priv.p);
    std::memcpy(priv.q, in.data() + 1284, sizeof priv.q);
}

inline bool is_all_zero(const std::uint8_t* data, std::size_t len) {
    std::uint8_t acc = 0;
    for (std::size_t i = 0; i < len; ++i) acc = static_cast<std::uint8_t>(acc | data[i]);
    return acc == 0;
}

}  // namespace own_detail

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
    if (!encoded.ok()) {
        return Result<std::string>::err(encoded.error().code, encoded.error().message);
    }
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
    for (std::size_t i = 0; i < kOwnSlotCount; ++i) fill_random(meta.slots[i]);

    SecretArray<32> base_key;
    SecretArray<32> dek;
    SecretArray<32> private_key_key;
    SecretArray<32> seed;
    if (hrt_pbkdf2_hmac_sha256(base_key.data(), reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), meta.salt.data(), meta.salt.size(), meta.iterations,
                               32) != HRT_CRYPTO_OK ||
        !fill_random(dek.data(), dek.size()) || !fill_random(private_key_key.data(), private_key_key.size()) ||
        !fill_random(seed.data(), seed.size())) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "crypto primitive failed");
    }

    SecretArray<kTokenBytes> real_token;
    std::memcpy(real_token.data(), "HRT1REAL", 8);
    std::memcpy(real_token.data() + 8, private_key_key.data(), 32);
    {
        SecretArray<32> slot_key;
        if (derive_slot_key(slot_key.data(), base_key.data(), 0) != HRT_CRYPTO_OK) {
            hrt_secure_zero(json.data(), json.size());
            return Result<std::string>::err(ErrorCode::internal, "slot key derivation failed");
        }
        std::uint8_t aad[kSlotAadBytes + 1];
        make_slot_aad(aad, 0);
        if (hrt_aes256_gcm_encrypt(slot_key.data(), meta.slots[0].nonce.data(), aad, sizeof aad,
                                   real_token.data(), real_token.size(),
                                   meta.slots[0].ciphertext.data(), meta.slots[0].tag.data()) !=
            HRT_CRYPTO_OK) {
            hrt_secure_zero(json.data(), json.size());
            return Result<std::string>::err(ErrorCode::internal, "slot encryption failed");
        }
    }
    if (duress_password.has_value()) {
        SecretArray<32> duress_base;
        SecretArray<kTokenBytes> duress_token;
        std::memcpy(duress_token.data(), "HRT1WIPE", 8);
        if (hrt_pbkdf2_hmac_sha256(duress_base.data(),
                                   reinterpret_cast<const std::uint8_t*>(duress_password->data()),
                                   duress_password->size(), meta.salt.data(), meta.salt.size(),
                                   meta.iterations, 32) != HRT_CRYPTO_OK) {
            hrt_secure_zero(json.data(), json.size());
            return Result<std::string>::err(ErrorCode::internal, "duress KDF failed");
        }
        SecretArray<32> slot_key;
        if (derive_slot_key(slot_key.data(), duress_base.data(), 1) != HRT_CRYPTO_OK) {
            hrt_secure_zero(json.data(), json.size());
            return Result<std::string>::err(ErrorCode::internal, "duress slot key failed");
        }
        std::uint8_t aad[kSlotAadBytes + 1];
        make_slot_aad(aad, 1);
        if (hrt_aes256_gcm_encrypt(slot_key.data(), meta.slots[1].nonce.data(), aad, sizeof aad,
                                   duress_token.data(), duress_token.size(),
                                   meta.slots[1].ciphertext.data(), meta.slots[1].tag.data()) !=
            HRT_CRYPTO_OK) {
            hrt_secure_zero(json.data(), json.size());
            return Result<std::string>::err(ErrorCode::internal, "duress slot encryption failed");
        }
    }

    SecretArray<kPrivateBlobBytes> private_blob;
    serialize_private_key(private_key, private_blob.data());
    std::uint8_t private_aad[kPrivateAadBytes] = {};
    std::memcpy(private_aad, kPrivateAadLabel, kPrivateAadBytes);
    if (hrt_aes256_gcm_encrypt(private_key_key.data(), meta.private_key_nonce.data(), private_aad,
                               sizeof private_aad, private_blob.data(), private_blob.size(),
                               meta.private_key_ciphertext.data(), meta.private_key_tag.data()) !=
        HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "private key encryption failed");
    }

    hrt_rsa_public_key pub{};
    std::memcpy(pub.n, private_key.n, sizeof private_key.n);
    pub.e = private_key.e;
    if (hrt_rsa_oaep_encrypt(&pub, dek.data(), dek.size(), seed.data(),
                             meta.wrapped_dek.data()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "DEK wrap failed");
    }

    std::array<std::uint8_t, kOwnMetadataSize> metadata_bytes;
    encode_own_metadata(meta, metadata_bytes);
    const auto header = make_sealed_header(StorageMode::own_aes_rsa, kOwnMetadataSize);
    std::vector<std::uint8_t> aad;
    aad.reserve(header.size() + metadata_bytes.size());
    aad.insert(aad.end(), header.begin(), header.end());
    aad.insert(aad.end(), metadata_bytes.begin(), metadata_bytes.end());

    std::vector<std::uint8_t> ciphertext(json.size() + 16);
    const auto* json_bytes = reinterpret_cast<const std::uint8_t*>(json.data());
    if (hrt_aes256_gcm_encrypt(dek.data(), meta.payload_nonce.data(), aad.data(), aad.size(),
                               json_bytes, json.size(), ciphertext.data(),
                               ciphertext.data() + json.size()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "payload encryption failed");
    }
    hrt_secure_zero(json.data(), json.size());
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
    if (hrt_pbkdf2_hmac_sha256(base_key.data(), reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), meta.salt.data(), meta.salt.size(), meta.iterations,
                               32) != HRT_CRYPTO_OK) {
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    bool real_found = false;
    bool duress_found = false;
    bool bad_token = false;
    SecretArray<32> private_key_key;
    for (std::size_t i = 0; i < kOwnSlotCount; ++i) {
        SecretArray<32> slot_key;
        if (derive_slot_key(slot_key.data(), base_key.data(), static_cast<std::uint8_t>(i)) !=
            HRT_CRYPTO_OK) {
            result.status = OwnOpenStatus::corrupt;
            return result;
        }
        std::uint8_t aad[kSlotAadBytes + 1];
        make_slot_aad(aad, static_cast<std::uint8_t>(i));
        SecretArray<kTokenBytes> token;
        if (hrt_aes256_gcm_decrypt(slot_key.data(), meta.slots[i].nonce.data(), aad, sizeof aad,
                                   meta.slots[i].ciphertext.data(), meta.slots[i].ciphertext.size(),
                                   token.data(), meta.slots[i].tag.data()) != HRT_CRYPTO_OK) {
            continue;
        }
        static constexpr std::uint8_t kRealPrefix[8] = {'H', 'R', 'T', '1', 'R', 'E', 'A', 'L'};
        static constexpr std::uint8_t kWipePrefix[8] = {'H', 'R', 'T', '1', 'W', 'I', 'P', 'E'};
        if (hrt_ct_equal(token.data(), kRealPrefix, 8) == 1) {
            if (real_found) {
                bad_token = true;
                break;
            }
            std::memcpy(private_key_key.data(), token.data() + 8, 32);
            real_found = true;
        } else if (hrt_ct_equal(token.data(), kWipePrefix, 8) == 1) {
            if (!is_all_zero(token.data() + 8, 32) || duress_found) {
                bad_token = true;
                break;
            }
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
    const std::string_view payload_aad(bytes.data(), kSealedHeaderBytes + container.metadata.size());
    if (hrt_aes256_gcm_decrypt(dek.data(), meta.payload_nonce.data(),
                               reinterpret_cast<const std::uint8_t*>(payload_aad.data()),
                               payload_aad.size(), container.ciphertext.data(), ct_len, plain.data(),
                               tag) != HRT_CRYPTO_OK) {
        hrt_secure_zero(&priv, sizeof priv);
        result.status = OwnOpenStatus::corrupt;
        return result;
    }
    const std::string plaintext(reinterpret_cast<const char*>(plain.data()), plain.size());
    hrt_secure_zero(plain.data(), plain.size());
    const auto vault_res = decode_vault(plaintext);
    if (!vault_res.ok()) {
        result.status = OwnOpenStatus::corrupt;
        hrt_secure_zero(&priv, sizeof priv);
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

inline Result<std::string> reseal_own_vault_with_metadata(const Vault& vault,
                                                          const OwnMetadata& metadata) {
    using namespace own_detail;
    std::array<std::uint8_t, kOwnMetadataSize> metadata_bytes;
    encode_own_metadata(metadata, metadata_bytes);
    const auto checked = decode_own_metadata(metadata_bytes);
    if (!checked.ok()) {
        return Result<std::string>::err(checked.error().code, checked.error().message);
    }
    const auto encoded = encode_vault(vault);
    if (!encoded.ok()) {
        return Result<std::string>::err(encoded.error().code, encoded.error().message);
    }
    std::string json = encoded.value();
    OwnMetadata meta = metadata;
    SecretArray<32> dek;
    SecretArray<32> seed;
    if (!fill_random(dek.data(), dek.size()) || !fill_random(seed.data(), seed.size()) ||
        !fill_random(meta.payload_nonce.data(), meta.payload_nonce.size())) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "random generator failed");
    }
    hrt_rsa_public_key pub{};
    std::memcpy(pub.n, meta.n.data(), sizeof pub.n);
    pub.e = meta.e;
    if (hrt_rsa_oaep_encrypt(&pub, dek.data(), dek.size(), seed.data(),
                             meta.wrapped_dek.data()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "DEK wrap failed");
    }
    encode_own_metadata(meta, metadata_bytes);
    const auto header = make_sealed_header(StorageMode::own_aes_rsa, kOwnMetadataSize);
    std::vector<std::uint8_t> aad;
    aad.reserve(header.size() + metadata_bytes.size());
    aad.insert(aad.end(), header.begin(), header.end());
    aad.insert(aad.end(), metadata_bytes.begin(), metadata_bytes.end());
    std::vector<std::uint8_t> ciphertext(json.size() + 16);
    const auto* json_bytes = reinterpret_cast<const std::uint8_t*>(json.data());
    if (hrt_aes256_gcm_encrypt(dek.data(), meta.payload_nonce.data(), aad.data(), aad.size(),
                               json_bytes, json.size(), ciphertext.data(),
                               ciphertext.data() + json.size()) != HRT_CRYPTO_OK) {
        hrt_secure_zero(json.data(), json.size());
        return Result<std::string>::err(ErrorCode::internal, "payload encryption failed");
    }
    hrt_secure_zero(json.data(), json.size());
    const std::vector<std::uint8_t> metadata_vec(metadata_bytes.begin(), metadata_bytes.end());
    return encode_sealed_container(StorageMode::own_aes_rsa, metadata_vec, ciphertext);
}

}  // namespace hrt
