#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "hrt/base/result.h"
#include "hrt/crypto/endian.h"
#include "hrt/crypto/rsa_key.h"

namespace hrt {

inline constexpr std::uint32_t kOwnPbkdf2Iterations = 600000;
inline constexpr std::uint32_t kOwnPbkdf2MaxIterations = 10000000;
inline constexpr std::size_t kOwnSlotCount = 4;
inline constexpr std::size_t kOwnSlotNonceBytes = 12;
inline constexpr std::size_t kOwnSlotCiphertextBytes = 40;
inline constexpr std::size_t kOwnSlotTagBytes = 16;
inline constexpr std::size_t kOwnSlotBytes =
    kOwnSlotNonceBytes + kOwnSlotCiphertextBytes + kOwnSlotTagBytes;
inline constexpr std::size_t kOwnMetadataSize = 2916;

struct OwnSlot {
    std::array<std::uint8_t, kOwnSlotNonceBytes> nonce{};
    std::array<std::uint8_t, kOwnSlotCiphertextBytes> ciphertext{};
    std::array<std::uint8_t, kOwnSlotTagBytes> tag{};
};

struct OwnMetadata {
    std::array<std::uint8_t, 512> n{};
    std::uint32_t e{};
    std::array<std::uint8_t, 32> salt{};
    std::uint32_t iterations{};
    std::array<OwnSlot, kOwnSlotCount> slots{};
    std::array<std::uint8_t, 12> private_key_nonce{};
    std::array<std::uint8_t, 1540> private_key_ciphertext{};
    std::array<std::uint8_t, 16> private_key_tag{};
    std::array<std::uint8_t, 512> wrapped_dek{};
    std::array<std::uint8_t, 12> payload_nonce{};
};

inline Result<OwnMetadata> decode_own_metadata(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != kOwnMetadataSize) {
        return Result<OwnMetadata>::err(ErrorCode::corrupt_data, "own vault metadata has wrong size");
    }
    OwnMetadata meta{};
    std::memcpy(meta.n.data(), bytes.data(), meta.n.size());
    meta.e = hrt_load_be32(bytes.data() + 512);
    std::memcpy(meta.salt.data(), bytes.data() + 516, meta.salt.size());
    meta.iterations = hrt_load_be32(bytes.data() + 548);
    std::size_t offset = 552;
    for (OwnSlot& slot : meta.slots) {
        std::memcpy(slot.nonce.data(), bytes.data() + offset, slot.nonce.size());
        offset += slot.nonce.size();
        std::memcpy(slot.ciphertext.data(), bytes.data() + offset, slot.ciphertext.size());
        offset += slot.ciphertext.size();
        std::memcpy(slot.tag.data(), bytes.data() + offset, slot.tag.size());
        offset += slot.tag.size();
    }
    std::memcpy(meta.private_key_nonce.data(), bytes.data() + offset, meta.private_key_nonce.size());
    offset += meta.private_key_nonce.size();
    std::memcpy(meta.private_key_ciphertext.data(), bytes.data() + offset,
                meta.private_key_ciphertext.size());
    offset += meta.private_key_ciphertext.size();
    std::memcpy(meta.private_key_tag.data(), bytes.data() + offset, meta.private_key_tag.size());
    offset += meta.private_key_tag.size();
    std::memcpy(meta.wrapped_dek.data(), bytes.data() + offset, meta.wrapped_dek.size());
    offset += meta.wrapped_dek.size();
    std::memcpy(meta.payload_nonce.data(), bytes.data() + offset, meta.payload_nonce.size());

    if (meta.iterations < kOwnPbkdf2Iterations || meta.iterations > kOwnPbkdf2MaxIterations) {
        return Result<OwnMetadata>::err(ErrorCode::corrupt_data, "unsupported vault KDF iteration count");
    }
    if (meta.e != HRT_RSA_PUBLIC_EXPONENT) {
        return Result<OwnMetadata>::err(ErrorCode::corrupt_data, "unsupported RSA exponent");
    }
    hrt_rsa_public_key pub{};
    std::memcpy(pub.n, meta.n.data(), sizeof pub.n);
    pub.e = meta.e;
    if (hrt_rsa_validate_public(&pub) != HRT_CRYPTO_OK) {
        return Result<OwnMetadata>::err(ErrorCode::corrupt_data, "invalid RSA public key in metadata");
    }
    return Result<OwnMetadata>::ok(meta);
}

inline void encode_own_metadata(const OwnMetadata& meta,
                                std::array<std::uint8_t, kOwnMetadataSize>& out) {
    out.fill(0);
    std::memcpy(out.data(), meta.n.data(), meta.n.size());
    hrt_store_be32(out.data() + 512, meta.e);
    std::memcpy(out.data() + 516, meta.salt.data(), meta.salt.size());
    hrt_store_be32(out.data() + 548, meta.iterations);
    std::size_t offset = 552;
    for (const OwnSlot& slot : meta.slots) {
        std::memcpy(out.data() + offset, slot.nonce.data(), slot.nonce.size());
        offset += slot.nonce.size();
        std::memcpy(out.data() + offset, slot.ciphertext.data(), slot.ciphertext.size());
        offset += slot.ciphertext.size();
        std::memcpy(out.data() + offset, slot.tag.data(), slot.tag.size());
        offset += slot.tag.size();
    }
    std::memcpy(out.data() + offset, meta.private_key_nonce.data(), meta.private_key_nonce.size());
    offset += meta.private_key_nonce.size();
    std::memcpy(out.data() + offset, meta.private_key_ciphertext.data(),
                meta.private_key_ciphertext.size());
    offset += meta.private_key_ciphertext.size();
    std::memcpy(out.data() + offset, meta.private_key_tag.data(), meta.private_key_tag.size());
    offset += meta.private_key_tag.size();
    std::memcpy(out.data() + offset, meta.wrapped_dek.data(), meta.wrapped_dek.size());
    offset += meta.wrapped_dek.size();
    std::memcpy(out.data() + offset, meta.payload_nonce.data(), meta.payload_nonce.size());
}

}  // namespace hrt
