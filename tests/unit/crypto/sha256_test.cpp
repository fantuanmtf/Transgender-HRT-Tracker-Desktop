#include <array>
#include <cstdint>
#include <cstring>
#include <string>

#include "hrt/crypto/sha256.h"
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
std::string digest_hex(const void* data, std::size_t len) {
    std::uint8_t out[32] = {};
    EXPECT_EQ(hrt_sha256(out, static_cast<const std::uint8_t*>(data), len), HRT_CRYPTO_OK);
    return to_hex(out, sizeof out);
}
}  // namespace

TEST(sha256_known_answers) {
    EXPECT_EQ(digest_hex("", 0),
              std::string("e3b0c44298fc1c149afbf4c8996fb924"
                          "27ae41e4649b934ca495991b7852b855"));
    EXPECT_EQ(digest_hex("abc", 3),
              std::string("ba7816bf8f01cfea414140de5dae2223"
                          "b00361a396177a9cb410ff61f20015ad"));
    std::string million(1000000, 'a');
    EXPECT_EQ(digest_hex(million.data(), million.size()),
              std::string("cdc76e5c9914fb9281a1c7e284d73e67"
                          "f1809a48a497200e046d39ccc7112cd0"));
}

TEST(sha256_incremental_matches_one_shot) {
    std::string message;
    for (int i = 0; i < 1000; ++i) message.push_back(static_cast<char>(i % 251));
    std::uint8_t one[32] = {};
    EXPECT_EQ(hrt_sha256(one, reinterpret_cast<const std::uint8_t*>(message.data()), message.size()),
              HRT_CRYPTO_OK);
    hrt_sha256_ctx ctx;
    hrt_sha256_init(&ctx);
    EXPECT_EQ(hrt_sha256_update(&ctx, reinterpret_cast<const std::uint8_t*>(message.data()), 1),
              HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_sha256_update(&ctx, reinterpret_cast<const std::uint8_t*>(message.data() + 1), 63),
              HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_sha256_update(&ctx, reinterpret_cast<const std::uint8_t*>(message.data() + 64),
                                message.size() - 64),
              HRT_CRYPTO_OK);
    std::uint8_t incremental[32] = {};
    EXPECT_EQ(hrt_sha256_final(&ctx, incremental), HRT_CRYPTO_OK);
    EXPECT_EQ(std::memcmp(one, incremental, sizeof one), 0);
    EXPECT_EQ(hrt_sha256(nullptr, nullptr, 1), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_sha256_update(&ctx, nullptr, 1), HRT_CRYPTO_ERR_INVALID);
}
