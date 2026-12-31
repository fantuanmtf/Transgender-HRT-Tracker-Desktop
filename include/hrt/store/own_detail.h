#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/crypto/aes_gcm.h"
#include "hrt/crypto/endian.h"
#include "hrt/crypto/hmac.h"
#include "hrt/crypto/pbkdf2.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/rsa_key.h"
#include "hrt/crypto/rsa_oaep.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"
#include "hrt/store/own_slots.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/secret_buffer.h"

namespace hrt {

namespace own_detail {

inline constexpr char kSlotKeyLabel[] = "HRTV1-SLOTKEY";
inline constexpr char kSlotAadLabel[] = "HRTV1-SLOT";
inline constexpr char kPrivateAadLabel[] = "HRTV1-PRIVKEY";
inline constexpr std::size_t kSlotKeyLabelBytes = 13;
inline constexpr std::size_t kSlotAadBytes = 10;
inline constexpr std::size_t kPrivateAadBytes = 13;
inline constexpr std::size_t kTokenBytes = 40;
inline constexpr std::size_t kPrivateBlobBytes = 1540;
inline constexpr std::uint8_t kPrivateKeyLabel[16] = {'H', 'R', 'T', 'V', '1', '-', 'P', 'R',
                                                     'I', 'V', 'K', 'E', 'Y', 'K', 'E', 'Y'};

inline bool fill_random(std::uint8_t* data, std::size_t len) {
    return hrt_rng_bytes(data, len) == HRT_CRYPTO_OK;
}

inline bool fill_random(OwnSlot& slot) {
    return fill_random(slot.nonce.data(), slot.nonce.size()) &&
           fill_random(slot.ciphertext.data(), slot.ciphertext.size()) &&
           fill_random(slot.tag.data(), slot.tag.size());
}

inline hrt_status derive_slot_key(std::uint8_t out[32], const std::uint8_t base[32],
                                  std::uint8_t index) {
    std::uint8_t data[kSlotKeyLabelBytes + 1] = {};
    std::memcpy(data, kSlotKeyLabel, kSlotKeyLabelBytes);
    data[kSlotKeyLabelBytes] = index;
    return hrt_hmac_sha256(out, base, 32, data, sizeof data);
}

inline hrt_status derive_private_key_key(std::uint8_t out[32], const std::uint8_t base[32]) {
    return hrt_hmac_sha256(out, base, 32, kPrivateKeyLabel, sizeof kPrivateKeyLabel);
}

inline void make_slot_aad(std::uint8_t out[kSlotAadBytes + 1], std::uint8_t index) {
    std::memcpy(out, kSlotAadLabel, kSlotAadBytes);
    out[kSlotAadBytes] = index;
}

inline void serialize_private_key(const hrt_rsa_private_key& priv,
                                  std::array<std::uint8_t, kPrivateBlobBytes>& out) {
    std::memcpy(out.data(), priv.n, sizeof priv.n);
    hrt_store_be32(out.data() + 512, priv.e);
    std::memcpy(out.data() + 516, priv.d, sizeof priv.d);
    std::memcpy(out.data() + 1028, priv.p, sizeof priv.p);
    std::memcpy(out.data() + 1284, priv.q, sizeof priv.q);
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

inline bool encrypt_slot(const std::uint8_t base[32], std::uint8_t index,
                         const std::array<std::uint8_t, kTokenBytes>& token, OwnSlot& slot) {
    std::uint8_t slot_key[32] = {};
    std::uint8_t aad[kSlotAadBytes + 1] = {};
    if (derive_slot_key(slot_key, base, index) != HRT_CRYPTO_OK) return false;
    make_slot_aad(aad, index);
    const hrt_status status =
        hrt_aes256_gcm_encrypt(slot_key, slot.nonce.data(), aad, sizeof aad, token.data(),
                               token.size(), slot.ciphertext.data(), slot.tag.data());
    hrt_secure_zero(slot_key, sizeof slot_key);
    return status == HRT_CRYPTO_OK;
}

inline void encode_metadata_without_slots(
    std::array<std::uint8_t, kOwnMetadataSize>& out, const OwnMetadata& metadata) {
    OwnMetadata zero = metadata;
    for (OwnSlot& slot : zero.slots) slot = OwnSlot{};
    encode_own_metadata(zero, out);
}

inline bool compute_auth_tag(std::array<std::uint8_t, 32>& out,
                             const std::uint8_t private_key_key[32],
                             const std::array<std::uint8_t, kSealedHeaderBytes>& header,
                             const std::array<std::uint8_t, kOwnMetadataSize>& meta_zero,
                             const std::vector<std::uint8_t>& ciphertext) {
    std::vector<std::uint8_t> data;
    data.reserve(header.size() + meta_zero.size() + ciphertext.size());
    data.insert(data.end(), header.begin(), header.end());
    data.insert(data.end(), meta_zero.begin(), meta_zero.end());
    data.insert(data.end(), ciphertext.begin(), ciphertext.end());
    const hrt_status status =
        hrt_hmac_sha256(out.data(), private_key_key, 32, data.data(), data.size());
    hrt_secure_zero(data.data(), data.size());
    return status == HRT_CRYPTO_OK;
}

inline hrt_rsa_public_key public_from_metadata(const OwnMetadata& meta) {
    hrt_rsa_public_key pub{};
    std::memcpy(pub.n, meta.n.data(), sizeof pub.n);
    pub.e = meta.e;
    return pub;
}

}  // namespace own_detail

}  // namespace hrt
