#include <array>
#include <cstdint>
#include <cstring>
#include <string>

#include "hrt/crypto/rsa_key.h"
#include "hrt/crypto/rsa_keygen.h"
#include "hrt/crypto/rsa_oaep.h"
#include "support/test.h"
#include "vectors/rsa4096_fixture.h"

namespace {
std::uint8_t nibble(char c) {
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
    return static_cast<std::uint8_t>(c - 'A' + 10);
}
template <std::size_t N>
std::array<std::uint8_t, N> from_hex(const char* hex) {
    std::array<std::uint8_t, N> out{};
    const std::size_t len = std::strlen(hex);
    EXPECT_EQ(len, N * 2);
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = static_cast<std::uint8_t>((nibble(hex[2 * i]) << 4) | nibble(hex[2 * i + 1]));
    }
    return out;
}
void fixture_keys(hrt_rsa_public_key* pub, hrt_rsa_private_key* priv) {
    const auto n = from_hex<512>(hrt_test_fixture::kRsaFixtureNHex);
    const auto d = from_hex<512>(hrt_test_fixture::kRsaFixtureDHex);
    const auto p = from_hex<256>(hrt_test_fixture::kRsaFixturePHex);
    const auto q = from_hex<256>(hrt_test_fixture::kRsaFixtureQHex);
    std::memcpy(pub->n, n.data(), n.size());
    pub->e = 65537;
    std::memcpy(priv->n, n.data(), n.size());
    priv->e = 65537;
    std::memcpy(priv->d, d.data(), d.size());
    std::memcpy(priv->p, p.data(), p.size());
    std::memcpy(priv->q, q.data(), q.size());
}
}  // namespace

TEST(rsa_fixture_validates) {
    hrt_rsa_public_key pub{};
    hrt_rsa_private_key priv{};
    fixture_keys(&pub, &priv);
    EXPECT_EQ(hrt_rsa_validate_public(&pub), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_rsa_validate_private(&priv), HRT_CRYPTO_OK);

    hrt_rsa_public_key bad_pub = pub;
    bad_pub.e = 3;
    EXPECT_EQ(hrt_rsa_validate_public(&bad_pub), HRT_CRYPTO_ERR_INVALID);
    bad_pub = pub;
    bad_pub.n[511] &= static_cast<std::uint8_t>(0xfeU);
    EXPECT_EQ(hrt_rsa_validate_public(&bad_pub), HRT_CRYPTO_ERR_INVALID);
    hrt_rsa_private_key bad_priv = priv;
    bad_priv.p[255] ^= 1U;
    EXPECT_EQ(hrt_rsa_validate_private(&bad_priv), HRT_CRYPTO_ERR_INVALID);
}

TEST(rsa_fixture_oaep_vector_decrypts) {
    hrt_rsa_public_key pub{};
    hrt_rsa_private_key priv{};
    fixture_keys(&pub, &priv);
    const auto ciphertext = from_hex<512>(hrt_test_fixture::kRsaFixtureOaepCiphertextHex);
    const auto message = from_hex<25>(hrt_test_fixture::kRsaFixtureOaepMessageHex);
    std::uint8_t out[446] = {};
    std::size_t out_len = 0;
    EXPECT_EQ(hrt_rsa_oaep_decrypt(&priv, ciphertext.data(), out, sizeof out, &out_len),
              HRT_CRYPTO_OK);
    EXPECT_EQ(out_len, message.size());
    EXPECT_EQ(std::memcmp(out, message.data(), message.size()), 0);
}

TEST(rsa_oaep_roundtrip_tamper_and_length_limits) {
    hrt_rsa_public_key pub{};
    hrt_rsa_private_key priv{};
    fixture_keys(&pub, &priv);
    std::array<std::uint8_t, 32> seed{};
    for (std::size_t i = 0; i < seed.size(); ++i) seed[i] = static_cast<std::uint8_t>(i + 1);
    std::array<std::uint8_t, 190> message{};
    for (std::size_t i = 0; i < message.size(); ++i) message[i] = static_cast<std::uint8_t>((i * 3) & 0xffU);
    std::array<std::uint8_t, 512> ciphertext{};
    EXPECT_EQ(hrt_rsa_oaep_encrypt(&pub, message.data(), message.size(), seed.data(), ciphertext.data()),
              HRT_CRYPTO_OK);
    std::uint8_t out[446] = {};
    std::size_t out_len = 0;
    EXPECT_EQ(hrt_rsa_oaep_decrypt(&priv, ciphertext.data(), out, sizeof out, &out_len),
              HRT_CRYPTO_OK);
    EXPECT_EQ(out_len, message.size());
    EXPECT_EQ(std::memcmp(out, message.data(), message.size()), 0);

    auto tampered = ciphertext;
    tampered[100] ^= 0x01U;
    EXPECT_EQ(hrt_rsa_oaep_decrypt(&priv, tampered.data(), out, sizeof out, &out_len),
              HRT_CRYPTO_ERR_AUTH);
    std::array<std::uint8_t, 191> too_long{};
    EXPECT_EQ(hrt_rsa_oaep_encrypt(&pub, too_long.data(), too_long.size(), seed.data(), ciphertext.data()),
              HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_rsa_oaep_encrypt(&pub, message.data(), message.size(), nullptr, ciphertext.data()),
              HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_rsa_oaep_decrypt(&priv, ciphertext.data(), out, 10, &out_len),
              HRT_CRYPTO_ERR_OVERFLOW);
}

TEST(rsa_generated_key_validates_and_roundtrips) {
#ifdef NDEBUG
    hrt_rsa_private_key priv{};
    EXPECT_EQ(hrt_rsa_generate(&priv), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_rsa_validate_private(&priv), HRT_CRYPTO_OK);
    hrt_rsa_public_key pub{};
    std::memcpy(pub.n, priv.n, sizeof pub.n);
    pub.e = priv.e;
    EXPECT_EQ(hrt_rsa_validate_public(&pub), HRT_CRYPTO_OK);
    const std::uint8_t message[11] = {'g', 'e', 'n', 'e', 'r', 'a', 't', 'e', 'd', '!', '!'};
    const std::uint8_t seed[32] = {7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
                                   7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};
    std::uint8_t ciphertext[512] = {};
    EXPECT_EQ(hrt_rsa_oaep_encrypt(&pub, message, sizeof message, seed, ciphertext), HRT_CRYPTO_OK);
    std::uint8_t out[64] = {};
    std::size_t out_len = 0;
    EXPECT_EQ(hrt_rsa_oaep_decrypt(&priv, ciphertext, out, sizeof out, &out_len), HRT_CRYPTO_OK);
    EXPECT_EQ(out_len, sizeof message);
    EXPECT_EQ(std::memcmp(out, message, sizeof message), 0);
#endif
}
