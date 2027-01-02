#include <cstdint>
#include <cstring>
#include <string>

#include "hrt/crypto/sha512.h"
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
    std::uint8_t out[64] = {};
    EXPECT_EQ(hrt_sha512(out, static_cast<const std::uint8_t*>(data), len), HRT_CRYPTO_OK);
    return to_hex(out, sizeof out);
}
}  // namespace

TEST(sha512_known_answers) {
    EXPECT_EQ(digest_hex("", 0),
              std::string("cf83e1357eefb8bdf1542850d66d8007"
                          "d620e4050b5715dc83f4a921d36ce9ce"
                          "47d0d13c5d85f2b0ff8318d2877eec2f"
                          "63b931bd47417a81a538327af927da3e"));
    EXPECT_EQ(digest_hex("abc", 3),
              std::string("ddaf35a193617abacc417349ae204131"
                          "12e6fa4e89a97ea20a9eeee64b55d39a"
                          "2192992a274fc1a836ba3c23a3feebbd"
                          "454d4423643ce80e2a9ac94fa54ca49f"));
}

TEST(sha512_incremental_matches_one_shot) {
    std::string message;
    for (int i = 0; i < 500; ++i) message.push_back(static_cast<char>((i * 7) % 256));
    std::uint8_t one[64] = {};
    EXPECT_EQ(hrt_sha512(one, reinterpret_cast<const std::uint8_t*>(message.data()), message.size()),
              HRT_CRYPTO_OK);
    hrt_sha512_ctx ctx;
    hrt_sha512_init(&ctx);
    EXPECT_EQ(hrt_sha512_update(&ctx, reinterpret_cast<const std::uint8_t*>(message.data()), 127),
              HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_sha512_update(&ctx, reinterpret_cast<const std::uint8_t*>(message.data() + 127),
                                message.size() - 127),
              HRT_CRYPTO_OK);
    std::uint8_t incremental[64] = {};
    EXPECT_EQ(hrt_sha512_final(&ctx, incremental), HRT_CRYPTO_OK);
    EXPECT_EQ(std::memcmp(one, incremental, sizeof one), 0);
    EXPECT_EQ(hrt_sha512(nullptr, nullptr, 1), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_sha512_update(&ctx, nullptr, 1), HRT_CRYPTO_ERR_INVALID);
}
