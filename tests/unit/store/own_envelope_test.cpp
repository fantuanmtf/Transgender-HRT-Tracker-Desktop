#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "hrt/store/own_envelope.h"
#include "hrt/store/own_slots.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"
#include "support/test.h"
#include "vectors/rsa4096_fixture.h"

using namespace hrt;

namespace {
std::vector<std::uint8_t> from_hex(const char* hex) {
    std::vector<std::uint8_t> out;
    auto nibble = [](char c) -> std::uint8_t {
        if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
        return static_cast<std::uint8_t>(c - 'A' + 10);
    };
    const std::size_t n = std::strlen(hex);
    out.reserve(n / 2);
    for (std::size_t i = 0; i + 1 < n; i += 2) {
        out.push_back(static_cast<std::uint8_t>((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
    }
    return out;
}
hrt_rsa_private_key fixture_private() {
    hrt_rsa_private_key key{};
    const auto n = from_hex(hrt_test_fixture::kRsaFixtureNHex);
    const auto d = from_hex(hrt_test_fixture::kRsaFixtureDHex);
    const auto p = from_hex(hrt_test_fixture::kRsaFixturePHex);
    const auto q = from_hex(hrt_test_fixture::kRsaFixtureQHex);
    EXPECT_EQ(n.size(), 512U);
    EXPECT_EQ(d.size(), 512U);
    EXPECT_EQ(p.size(), 256U);
    EXPECT_EQ(q.size(), 256U);
    std::memcpy(key.n, n.data(), 512);
    std::memcpy(key.d, d.data(), 512);
    std::memcpy(key.p, p.data(), 256);
    std::memcpy(key.q, q.data(), 256);
    key.e = 65537;
    return key;
}
Vault sample_vault() {
    return Vault{Profile{Direction::feminizing, 28, 1700, 65000},
                 {DoseEvent{1, "estradiol_oral", 2000, Instant{1767225600}}}};
}
const std::string kPassword = "correct horse battery staple";
const std::string kDuress = "duress code 9876";
}  // namespace

TEST(own_envelope_roundtrip_and_metadata) {
    const auto priv = fixture_private();
    const Vault vault = sample_vault();
    const auto sealed = seal_own_vault_with_key(vault, priv, kPassword, kDuress);
    EXPECT_TRUE(sealed.ok());
    const auto container = decode_sealed_container(sealed.value());
    EXPECT_TRUE(container.ok());
    EXPECT_EQ(container.value().mode, StorageMode::own_aes_rsa);
    const auto meta = decode_own_metadata(container.value().metadata);
    EXPECT_TRUE(meta.ok());
    EXPECT_EQ(meta.value().iterations, kOwnPbkdf2Iterations);
    EXPECT_EQ(meta.value().e, 65537U);
    for (std::size_t slot = 2; slot < kOwnSlotCount; ++slot) {
        bool all_zero = true;
        for (std::uint8_t b : meta.value().slots[slot].nonce) all_zero = all_zero && (b == 0);
        for (std::uint8_t b : meta.value().slots[slot].ciphertext) all_zero = all_zero && (b == 0);
        for (std::uint8_t b : meta.value().slots[slot].tag) all_zero = all_zero && (b == 0);
        EXPECT_FALSE(all_zero);
    }
    const OwnOpenResult opened = open_own_envelope(sealed.value(), kPassword);
    EXPECT_EQ(opened.status, OwnOpenStatus::opened);
    EXPECT_TRUE(opened.has_private_key);
    EXPECT_EQ(opened.vault, vault);
    EXPECT_EQ(std::memcmp(opened.private_key.n, priv.n, 512), 0);
    EXPECT_EQ(std::memcmp(opened.private_key.d, priv.d, 512), 0);
}

TEST(own_envelope_wrong_password_and_duress) {
    const auto priv = fixture_private();
    const auto sealed = seal_own_vault_with_key(sample_vault(), priv, kPassword, kDuress).value();
    EXPECT_EQ(open_own_envelope(sealed, "not the password").status, OwnOpenStatus::wrong_password);
    const OwnOpenResult duress = open_own_envelope(sealed, kDuress);
    EXPECT_EQ(duress.status, OwnOpenStatus::duress);
    EXPECT_FALSE(duress.has_private_key);
    std::string damaged = sealed;
    damaged[damaged.size() - 20] ^= 1;
    EXPECT_EQ(open_own_envelope(damaged, kDuress).status, OwnOpenStatus::duress);
}

TEST(own_envelope_tampering_fails_closed) {
    const auto priv = fixture_private();
    const auto sealed = seal_own_vault_with_key(sample_vault(), priv, kPassword, kDuress).value();
    constexpr std::size_t kMetadataStart = 11;
    constexpr std::size_t kCipherStart = kMetadataStart + kOwnMetadataSize + 8;
    const std::array<std::size_t, 7> offsets = {
        0,                                   // magic
        5,                                   // mode
        kMetadataStart + 824,                // encrypted private-key nonce
        kMetadataStart + 2392,               // wrapped DEK
        kMetadataStart + 2904,               // payload nonce
        kCipherStart,                        // ciphertext
        sealed.size() - 1                    // GCM tag
    };
    for (std::size_t offset : offsets) {
        std::string tampered = sealed;
        tampered[offset] = static_cast<char>(tampered[offset] ^ 1);
        const OwnOpenResult result = open_own_envelope(tampered, kPassword);
        EXPECT_EQ(result.status, OwnOpenStatus::corrupt);
    }
}

TEST(own_envelope_rewrite_uses_fresh_randomness) {
    const auto priv = fixture_private();
    const Vault vault = sample_vault();
    const auto first = seal_own_vault_with_key(vault, priv, kPassword, kDuress).value();
    const auto second = seal_own_vault_with_key(vault, priv, kPassword, kDuress).value();
    EXPECT_NE(first, second);
    const auto m1 = decode_own_metadata(decode_sealed_container(first).value().metadata).value();
    const auto m2 = decode_own_metadata(decode_sealed_container(second).value().metadata).value();
    EXPECT_NE(m1.salt, m2.salt);
    EXPECT_NE(m1.payload_nonce, m2.payload_nonce);
    EXPECT_NE(m1.wrapped_dek, m2.wrapped_dek);
    EXPECT_TRUE(memcmp(m1.slots[2].ciphertext.data(), m2.slots[2].ciphertext.data(), 40) != 0);
    EXPECT_EQ(open_own_envelope(second, kPassword).status, OwnOpenStatus::opened);
}

TEST(own_envelope_rejects_bad_arguments_and_unused_duress) {
    const auto priv = fixture_private();
    EXPECT_FALSE(seal_own_vault_with_key(sample_vault(), priv, "", std::nullopt).ok());
    EXPECT_FALSE(seal_own_vault_with_key(sample_vault(), priv, kPassword, kPassword).ok());
    EXPECT_FALSE(seal_own_vault_with_key(sample_vault(), priv, kPassword, "").ok());
    auto bad = priv;
    bad.p[255] = static_cast<std::uint8_t>(bad.p[255] ^ 1);
    EXPECT_FALSE(seal_own_vault_with_key(sample_vault(), bad, kPassword, std::nullopt).ok());
    const auto sealed = seal_own_vault_with_key(sample_vault(), priv, kPassword, std::nullopt).value();
    EXPECT_EQ(open_own_envelope(sealed, kPassword).status, OwnOpenStatus::opened);
    const auto meta = decode_own_metadata(decode_sealed_container(sealed).value().metadata).value();
    bool slot1_zero = true;
    for (std::uint8_t b : meta.slots[1].ciphertext) slot1_zero = slot1_zero && (b == 0);
    EXPECT_FALSE(slot1_zero);
}

TEST(own_envelope_rejects_forged_payload_without_password) {
    const auto priv = fixture_private();
    const auto sealed = seal_own_vault_with_key(sample_vault(), priv, kPassword, kDuress).value();
    auto container = decode_sealed_container(sealed).value();
    auto meta = decode_own_metadata(container.metadata).value();
    Vault forged = sample_vault();
    forged.profile.age_years = 99;
    const std::string json = encode_vault(forged).value();
    OwnMetadata zero = meta;
    for (OwnSlot& slot : zero.slots) slot = OwnSlot{};
    std::array<std::uint8_t, kOwnMetadataSize> zero_bytes = {};
    encode_own_metadata(zero, zero_bytes);
    const auto header = make_sealed_header(StorageMode::own_aes_rsa, kOwnMetadataSize);
    std::vector<std::uint8_t> aad(header.begin(), header.end());
    aad.insert(aad.end(), zero_bytes.begin(), zero_bytes.end());

    std::array<std::uint8_t, 32> dek = {};
    std::array<std::uint8_t, 32> seed = {};
    std::array<std::uint8_t, 12> nonce = {};
    EXPECT_EQ(hrt_rng_bytes(dek.data(), dek.size()), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_rng_bytes(seed.data(), seed.size()), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_rng_bytes(nonce.data(), nonce.size()), HRT_CRYPTO_OK);
    hrt_rsa_public_key pub{};
    std::memcpy(pub.n, meta.n.data(), sizeof pub.n);
    pub.e = meta.e;
    std::array<std::uint8_t, 512> wrapped = {};
    EXPECT_EQ(hrt_rsa_oaep_encrypt(&pub, dek.data(), dek.size(), seed.data(), wrapped.data()),
              HRT_CRYPTO_OK);
    meta.wrapped_dek = wrapped;
    meta.payload_nonce = nonce;
    std::vector<std::uint8_t> cipher(json.size() + 16);
    EXPECT_EQ(hrt_aes256_gcm_encrypt(dek.data(), nonce.data(), aad.data(), aad.size(),
                                     reinterpret_cast<const std::uint8_t*>(json.data()), json.size(),
                                     cipher.data(), cipher.data() + json.size()),
              HRT_CRYPTO_OK);
    std::array<std::uint8_t, kOwnMetadataSize> final_meta = {};
    encode_own_metadata(meta, final_meta);
    const std::vector<std::uint8_t> meta_vec(final_meta.begin(), final_meta.end());
    const auto forged_sealed =
        encode_sealed_container(StorageMode::own_aes_rsa, meta_vec, cipher).value();
    const OwnOpenResult opened = open_own_envelope(forged_sealed, kPassword);
    EXPECT_EQ(opened.status, OwnOpenStatus::corrupt);
}
