#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "hrt/crypto/hmac.h"
#include "hrt/crypto/pbkdf2.h"
#include "support/test.h"

namespace {
std::string to_hex(const std::uint8_t* data, std::size_t len) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(kHex[data[i] >> 4]);
        out.push_back(kHex[data[i] & 0x0fU]);
    }
    return out;
}
std::vector<std::uint8_t> bytes(const char* text) {
    return std::vector<std::uint8_t>(text, text + std::strlen(text));
}
}  // namespace

TEST(hmac_sha256_rfc4231_vectors) {
    std::vector<std::uint8_t> key1(20, 0x0b);
    const auto data1 = bytes("Hi There");
    std::uint8_t out256[32] = {};
    EXPECT_EQ(hrt_hmac_sha256(out256, key1.data(), key1.size(), data1.data(), data1.size()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out256, sizeof out256),
              std::string("b0344c61d8db38535ca8afceaf0bf12b"
                          "881dc200c9833da726e9376c2e32cff7"));
    const auto key2 = bytes("Jefe");
    const auto data2 = bytes("what do ya want for nothing?");
    std::uint8_t out2[32] = {};
    EXPECT_EQ(hrt_hmac_sha256(out2, key2.data(), key2.size(), data2.data(), data2.size()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out2, sizeof out2),
              std::string("5bdcc146bf60754e6a042426089575c7"
                          "5a003f089d2739839dec58b964ec3843"));
}

TEST(hmac_sha512_rfc4231_vectors) {
    std::vector<std::uint8_t> key1(20, 0x0b);
    const auto data1 = bytes("Hi There");
    std::uint8_t out[64] = {};
    EXPECT_EQ(hrt_hmac_sha512(out, key1.data(), key1.size(), data1.data(), data1.size()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out, sizeof out),
              std::string("87aa7cdea5ef619d4ff0b4241a1d6cb0"
                          "2379f4e2ce4ec2787ad0b30545e17cde"
                          "daa833b7d6b8a702038b274eaea3f4e4"
                          "be9d914eeb61f1702e696c203a126854"));
    const auto key2 = bytes("Jefe");
    const auto data2 = bytes("what do ya want for nothing?");
    std::uint8_t out2[64] = {};
    EXPECT_EQ(hrt_hmac_sha512(out2, key2.data(), key2.size(), data2.data(), data2.size()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out2, sizeof out2),
              std::string("164b7a7bfcf819e2e395fbe73b56e0a3"
                          "87bd64222e831fd610270cd7ea250554"
                          "9758bf75c05a994a6d034f65f8f0e6fd"
                          "caeab1a34d4a6b4b636e070a38bce737"));
}

TEST(pbkdf2_hmac_sha256_known_answers) {
    const auto password = bytes("password");
    const auto salt = bytes("salt");
    std::uint8_t out[32] = {};
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, password.data(), password.size(), salt.data(), salt.size(),
                                     1, sizeof out),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out, sizeof out),
              std::string("120fb6cffcf8b32c43e7225256c4f837"
                          "a86548c92ccc35480805987cb70be17b"));
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, password.data(), password.size(), salt.data(), salt.size(),
                                     2, sizeof out),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out, sizeof out),
              std::string("ae4d0c95af6b46d32d0adff928f06dd0"
                          "2a303f8ef3c251dfd6e2d85a95474c43"));
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, password.data(), password.size(), salt.data(), salt.size(),
                                     4096, sizeof out),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out, sizeof out),
              std::string("c5e478d59288c841aa530db6845c4c8d"
                          "962893a001ce4e11a4963873aa98134a"));
    std::uint8_t short_out[16] = {};
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(short_out, password.data(), password.size(), salt.data(),
                                     salt.size(), 1, sizeof short_out),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(short_out, sizeof short_out),
              std::string("120fb6cffcf8b32c43e7225256c4f837"));
}

TEST(pbkdf2_hmac_sha512_known_answer) {
    const auto password = bytes("password");
    const auto salt = bytes("salt");
    std::uint8_t out[64] = {};
    EXPECT_EQ(hrt_pbkdf2_hmac_sha512(out, password.data(), password.size(), salt.data(), salt.size(),
                                     1, sizeof out),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(out, sizeof out),
              std::string("867f70cf1ade02cff3752599a3a53dc4"
                          "af34c7a669815ae5d513554e1c8cf252"
                          "c02d470a285a0501bad999bfe943c08f"
                          "050235d7d68b1da55e63f73b60a57fce"));
}

TEST(hmac_and_pbkdf2_reject_invalid_arguments) {
    std::uint8_t out[64] = {};
    const std::uint8_t byte = 0;
    EXPECT_EQ(hrt_hmac_sha256(nullptr, &byte, 1, &byte, 1), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_hmac_sha256(out, nullptr, 1, &byte, 1), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_hmac_sha256(out, &byte, 0, &byte, 1), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_hmac_sha256(out, &byte, 1, nullptr, 1), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, &byte, 1, &byte, 1, 0, 32), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, &byte, 1, &byte, 1, 10000001, 32),
              HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, &byte, 1, &byte, 1, 1, 0), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(out, &byte, 1, &byte, 1, 1, 65), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_pbkdf2_hmac_sha256(nullptr, &byte, 1, &byte, 1, 1, 32), HRT_CRYPTO_ERR_INVALID);
}
