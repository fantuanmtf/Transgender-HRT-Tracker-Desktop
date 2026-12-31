#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>

#include "hrt/base/result.h"
#include "hrt/crypto/aes_gcm.h"
#include "hrt/crypto/endian.h"
#include "hrt/crypto/hmac.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/wipe.h"
#include "hrt/store/own_slots.h"

namespace hrt {

struct OpenSslMetadata {
    std::array<std::uint8_t, 32> salt{};
    std::uint32_t iterations{kOwnPbkdf2Iterations};
    std::array<OwnSlot, kOwnSlotCount> slots{};
    std::string cert_pem;
    std::string key_pem;
};

namespace openssl_detail {

inline constexpr char kSlotKeyLabel[] = "HRTV1-SLOTKEY";
inline constexpr char kSlotAadLabel[] = "HRTV1-SLOT";
inline constexpr std::size_t kSlotKeyLabelBytes = 13;
inline constexpr std::size_t kSlotAadBytes = 10;
inline constexpr std::size_t kTokenBytes = 40;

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

inline Result<void> make_slot(OwnSlot& slot, const std::uint8_t base[32], std::uint8_t index,
                              const std::array<std::uint8_t, kTokenBytes>& token) {
    std::uint8_t key[32] = {};
    std::uint8_t aad[kSlotAadBytes + 1] = {};
    if (derive_slot_key(key, base, index) != HRT_CRYPTO_OK ||
        hrt_rng_bytes(slot.nonce.data(), slot.nonce.size()) != HRT_CRYPTO_OK) {
        return Result<void>::err(ErrorCode::internal, "slot key preparation failed");
    }
    make_slot_aad(aad, index);
    const hrt_status status =
        hrt_aes256_gcm_encrypt(key, slot.nonce.data(), aad, sizeof aad, token.data(), token.size(),
                               slot.ciphertext.data(), slot.tag.data());
    hrt_secure_zero(key, sizeof key);
    if (status != HRT_CRYPTO_OK) {
        return Result<void>::err(ErrorCode::internal, "slot encryption failed");
    }
    return Result<void>::success();
}

inline bool is_all_zero(const std::uint8_t* data, std::size_t len) {
    std::uint8_t acc = 0;
    for (std::size_t i = 0; i < len; ++i) acc = static_cast<std::uint8_t>(acc | data[i]);
    return acc == 0;
}


}  // namespace openssl_detail

inline Result<OpenSslMetadata> encode_openssl_metadata(const OpenSslMetadata& metadata) {
    if (metadata.cert_pem.empty() || metadata.key_pem.empty() ||
        metadata.cert_pem.size() > (1U << 20) || metadata.key_pem.size() > (1U << 20) ||
        metadata.iterations < kOwnPbkdf2Iterations || metadata.iterations > kOwnPbkdf2MaxIterations) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "invalid OpenSSL metadata");
    }
    return Result<OpenSslMetadata>::ok(metadata);
}

inline Result<OpenSslMetadata> decode_openssl_metadata(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 312) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "truncated OpenSSL metadata");
    }
    OpenSslMetadata metadata{};
    std::memcpy(metadata.salt.data(), bytes.data(), metadata.salt.size());
    metadata.iterations = hrt_load_be32(bytes.data() + 32);
    std::size_t offset = 36;
    for (OwnSlot& slot : metadata.slots) {
        std::memcpy(slot.nonce.data(), bytes.data() + offset, slot.nonce.size());
        offset += slot.nonce.size();
        std::memcpy(slot.ciphertext.data(), bytes.data() + offset, slot.ciphertext.size());
        offset += slot.ciphertext.size();
        std::memcpy(slot.tag.data(), bytes.data() + offset, slot.tag.size());
        offset += slot.tag.size();
    }
    const std::uint32_t cert_len = hrt_load_be32(bytes.data() + offset);
    offset += 4;
    if (cert_len > bytes.size() - offset) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "truncated OpenSSL certificate");
    }
    metadata.cert_pem.assign(reinterpret_cast<const char*>(bytes.data() + offset), cert_len);
    offset += cert_len;
    if (bytes.size() - offset < 4) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "truncated OpenSSL key length");
    }
    const std::uint32_t key_len = hrt_load_be32(bytes.data() + offset);
    offset += 4;
    if (key_len != bytes.size() - offset) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "invalid OpenSSL key length");
    }
    metadata.key_pem.assign(reinterpret_cast<const char*>(bytes.data() + offset), key_len);
    return encode_openssl_metadata(metadata);
}

}  // namespace hrt
