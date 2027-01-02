#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "hrt/crypto/aes_gcm.h"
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
std::vector<std::uint8_t> from_hex(const std::string& text) {
    auto nibble = [](char c) -> std::uint8_t {
        if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
        return static_cast<std::uint8_t>(c - 'a' + 10);
    };
    std::vector<std::uint8_t> out;
    out.reserve(text.size() / 2);
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) {
        out.push_back(static_cast<std::uint8_t>((nibble(text[i]) << 4) | nibble(text[i + 1])));
    }
    return out;
}
}  // namespace

TEST(aes256_gcm_nist_empty_payload_16_zero_bytes) {
    const std::vector<std::uint8_t> key(32, 0);
    const std::vector<std::uint8_t> nonce(12, 0);
    const std::vector<std::uint8_t> pt(16, 0);
    std::vector<std::uint8_t> ct(16, 0xaa);
    std::array<std::uint8_t, 16> tag{};
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nonce.data(), nullptr, 0, pt.data(), pt.size(),
                                     ct.data(), tag.data()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(ct.data(), ct.size()), std::string("cea7403d4d606b6e074ec5d3baf39d18"));
    EXPECT_EQ(to_hex(tag.data(), tag.size()), std::string("d0d1c8a799996bf0265b98b5d48ab919"));
    std::vector<std::uint8_t> back(16, 0);
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), nonce.data(), nullptr, 0, ct.data(), ct.size(),
                                     back.data(), tag.data()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(back, pt);
}

TEST(aes256_gcm_64_byte_payload_with_aad) {
    const auto key = from_hex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308");
    const auto nonce = from_hex("cafebabefacedbaddecaf888");
    const auto pt = from_hex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
                             "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255");
    const auto aad = from_hex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
    std::vector<std::uint8_t> ct(pt.size(), 0);
    std::array<std::uint8_t, 16> tag{};
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nonce.data(), aad.data(), aad.size(), pt.data(),
                                     pt.size(), ct.data(), tag.data()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(ct.data(), ct.size()),
              std::string("522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
                          "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad"));
    EXPECT_EQ(to_hex(tag.data(), tag.size()), std::string("2df7cd675b4f09163b41ebf980a7f638"));
    std::vector<std::uint8_t> back(pt.size(), 0);
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), nonce.data(), aad.data(), aad.size(), ct.data(),
                                     ct.size(), back.data(), tag.data()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(back, pt);
}

TEST(aes256_gcm_nonempty_aad_and_empty_payload) {
    const std::vector<std::uint8_t> key(32, 0);
    const std::vector<std::uint8_t> nonce(12, 0);
    const auto aad = from_hex("010203");
    std::array<std::uint8_t, 16> tag{};
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nonce.data(), aad.data(), aad.size(), nullptr, 0,
                                     nullptr, tag.data()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(tag.data(), tag.size()), std::string("e976d17c1ab423ca0ab49b39934a5609"));

    const auto text = from_hex("68656c6c6f20776f726c64");
    std::vector<std::uint8_t> ct(text.size(), 0);
    std::array<std::uint8_t, 16> tag2{};
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nonce.data(), aad.data(), aad.size(), text.data(),
                                     text.size(), ct.data(), tag2.data()),
              HRT_CRYPTO_OK);
    EXPECT_EQ(to_hex(ct.data(), ct.size()), std::string("a6c22c5122401c017522a1"));
    EXPECT_EQ(to_hex(tag2.data(), tag2.size()), std::string("093bdd7a5e3e47f826a897876e3bf2bc"));
}

TEST(aes256_gcm_rejects_tampering_and_bad_arguments) {
    const auto key = from_hex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308");
    const auto nonce = from_hex("cafebabefacedbaddecaf888");
    const auto aad = from_hex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
    const auto pt = from_hex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72");
    std::vector<std::uint8_t> ct(pt.size(), 0);
    std::array<std::uint8_t, 16> tag{};
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nonce.data(), aad.data(), aad.size(), pt.data(),
                                     pt.size(), ct.data(), tag.data()),
              HRT_CRYPTO_OK);
    std::vector<std::uint8_t> out(pt.size(), 0x5a);
    auto bad_ct = ct;
    bad_ct[0] ^= 0x01;
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), nonce.data(), aad.data(), aad.size(),
                                     bad_ct.data(), bad_ct.size(), out.data(), tag.data()),
              HRT_CRYPTO_ERR_AUTH);
    for (std::uint8_t b : out) EXPECT_EQ(b, 0x5a);
    auto bad_tag = tag;
    bad_tag[15] ^= 0x80;
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), nonce.data(), aad.data(), aad.size(), ct.data(),
                                     ct.size(), out.data(), bad_tag.data()),
              HRT_CRYPTO_ERR_AUTH);
    auto bad_aad = aad;
    bad_aad[0] ^= 0x01;
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), nonce.data(), bad_aad.data(), bad_aad.size(),
                                     ct.data(), ct.size(), out.data(), tag.data()),
              HRT_CRYPTO_ERR_AUTH);
    auto bad_nonce = nonce;
    bad_nonce[0] ^= 0x01;
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), bad_nonce.data(), aad.data(), aad.size(),
                                     ct.data(), ct.size(), out.data(), tag.data()),
              HRT_CRYPTO_ERR_AUTH);
    auto bad_key = key;
    bad_key[31] ^= 0x01;
    EXPECT_EQ(hrt_aes256_gcm_decrypt(bad_key.data(), nonce.data(), aad.data(), aad.size(),
                                     ct.data(), ct.size(), out.data(), tag.data()),
              HRT_CRYPTO_ERR_AUTH);
    EXPECT_EQ(hrt_aes256_gcm_encrypt(nullptr, nonce.data(), nullptr, 0, nullptr, 0, nullptr,
                                     tag.data()),
              HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nullptr, nullptr, 0, nullptr, 0, nullptr,
                                     tag.data()),
              HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_aes256_gcm_encrypt(key.data(), nonce.data(), nullptr, 1, nullptr, 0, nullptr,
                                     tag.data()),
              HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_aes256_gcm_decrypt(key.data(), nonce.data(), aad.data(), aad.size(), ct.data(),
                                     ct.size(), out.data(), nullptr),
              HRT_CRYPTO_ERR_INVALID);
}
