#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/crypto/endian.h"

namespace hrt {

inline constexpr std::size_t kSealedHeaderBytes = 11;
inline constexpr std::uint8_t kSealedVersion = 1;

enum class StorageMode : std::uint8_t {
    plaintext = 0,
    own_aes_rsa = 1,
    gpg_pqc = 3,
    openssl = 4,
};

struct SealedContainer {
    std::uint8_t version{kSealedVersion};
    StorageMode mode{StorageMode::own_aes_rsa};
    std::vector<std::uint8_t> metadata;
    std::vector<std::uint8_t> ciphertext;
};

inline std::array<std::uint8_t, kSealedHeaderBytes> make_sealed_header(StorageMode mode,
                                                                       std::uint32_t metadata_len) {
    std::array<std::uint8_t, kSealedHeaderBytes> header{};
    header[0] = 'H';
    header[1] = 'R';
    header[2] = 'T';
    header[3] = 'V';
    header[4] = kSealedVersion;
    header[5] = static_cast<std::uint8_t>(mode);
    header[6] = 0;
    hrt_store_be32(header.data() + 7, metadata_len);
    return header;
}

inline Result<std::string> encode_sealed_container(StorageMode mode,
                                                   const std::vector<std::uint8_t>& metadata,
                                                   const std::vector<std::uint8_t>& ciphertext) {
    if (mode != StorageMode::own_aes_rsa && mode != StorageMode::gpg_pqc &&
        mode != StorageMode::openssl) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "invalid sealed vault mode");
    }
    if (metadata.size() > 0xffffffffULL) {
        return Result<std::string>::err(ErrorCode::out_of_range, "vault metadata is too large");
    }
    const auto header = make_sealed_header(mode, static_cast<std::uint32_t>(metadata.size()));
    std::string out;
    out.reserve(header.size() + metadata.size() + 8 + ciphertext.size());
    out.append(reinterpret_cast<const char*>(header.data()), header.size());
    out.append(reinterpret_cast<const char*>(metadata.data()), metadata.size());
    std::uint8_t length[8] = {};
    hrt_store_be64(length, static_cast<std::uint64_t>(ciphertext.size()));
    out.append(reinterpret_cast<const char*>(length), sizeof length);
    out.append(reinterpret_cast<const char*>(ciphertext.data()), ciphertext.size());
    return Result<std::string>::ok(std::move(out));
}

inline Result<SealedContainer> decode_sealed_container(std::string_view bytes) {
    if (bytes.size() < kSealedHeaderBytes + 8) {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data, "truncated sealed vault");
    }
    if (bytes[0] != 'H' || bytes[1] != 'R' || bytes[2] != 'T' || bytes[3] != 'V') {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data, "invalid sealed vault magic");
    }
    if (static_cast<std::uint8_t>(bytes[4]) != kSealedVersion) {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data, "unsupported sealed vault version");
    }
    const std::uint8_t raw_mode = static_cast<std::uint8_t>(bytes[5]);
    if (raw_mode != static_cast<std::uint8_t>(StorageMode::own_aes_rsa) &&
        raw_mode != static_cast<std::uint8_t>(StorageMode::gpg_pqc) &&
        raw_mode != static_cast<std::uint8_t>(StorageMode::openssl)) {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data, "invalid sealed vault mode");
    }
    if (static_cast<std::uint8_t>(bytes[6]) != 0) {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data, "invalid sealed vault header");
    }
    const std::uint32_t metadata_len =
        hrt_load_be32(reinterpret_cast<const std::uint8_t*>(bytes.data() + 7));
    const std::size_t after_header = kSealedHeaderBytes;
    if (metadata_len > bytes.size() - after_header - 8) {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data, "truncated sealed vault metadata");
    }
    const std::size_t length_offset = after_header + metadata_len;
    const std::uint64_t ciphertext_len = hrt_load_be64(
        reinterpret_cast<const std::uint8_t*>(bytes.data() + length_offset));
    const std::size_t cipher_start = length_offset + 8;
    const std::size_t remaining = bytes.size() - cipher_start;
    if (ciphertext_len > remaining || static_cast<std::size_t>(ciphertext_len) != remaining) {
        return Result<SealedContainer>::err(ErrorCode::corrupt_data,
                                            "sealed vault ciphertext length mismatch");
    }
    SealedContainer container{};
    container.version = kSealedVersion;
    container.mode = static_cast<StorageMode>(raw_mode);
    const auto* data = reinterpret_cast<const std::uint8_t*>(bytes.data());
    container.metadata.assign(data + after_header, data + after_header + metadata_len);
    container.ciphertext.assign(data + cipher_start, data + cipher_start + remaining);
    return Result<SealedContainer>::ok(std::move(container));
}

}  // namespace hrt
