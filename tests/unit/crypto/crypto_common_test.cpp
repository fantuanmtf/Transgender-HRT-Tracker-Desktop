#include <cstdint>
#include <string>

#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"
#include "support/test.h"

extern "C" int hrt_c11_crypto_smoke(unsigned char out_hash[32]);

namespace {
std::string hex(const std::uint8_t* bytes, std::size_t len) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(kDigits[bytes[i] >> 4]);
        out.push_back(kDigits[bytes[i] & 0x0fU]);
    }
    return out;
}
}  // namespace

TEST(c11_header_smoke_links_from_c_translation_unit) {
    std::uint8_t digest[32] = {};
    EXPECT_EQ(hrt_c11_crypto_smoke(digest), 0);
    EXPECT_EQ(hex(digest, sizeof digest),
              std::string("ba7816bf8f01cfea414140de5dae2223"
                          "b00361a396177a9cb410ff61f20015ad"));
}

TEST(wipe_zeroes_all_bytes) {
    std::uint8_t bytes[5] = {1, 2, 3, 4, 5};
    hrt_secure_zero(bytes, sizeof bytes);
    for (std::uint8_t b : bytes) EXPECT_EQ(b, 0);
    hrt_secure_zero(nullptr, 0);
}

TEST(ct_equal_compares_exact_bytes) {
    const std::uint8_t a[4] = {0x10, 0x20, 0x30, 0x40};
    const std::uint8_t b[4] = {0x10, 0x20, 0x30, 0x40};
    const std::uint8_t c[4] = {0x10, 0x20, 0x31, 0x40};
    EXPECT_EQ(hrt_ct_equal(a, b, sizeof a), 1);
    EXPECT_EQ(hrt_ct_equal(a, c, sizeof a), 0);
    EXPECT_EQ(hrt_ct_equal(a, a, 0), 1);
}

TEST(os_rng_fills_and_detects_failure) {
    std::uint8_t first[64] = {};
    std::uint8_t second[64] = {};
    EXPECT_EQ(hrt_rng_bytes(first, sizeof first), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_rng_bytes(second, sizeof second), HRT_CRYPTO_OK);
    bool any_nonzero = false;
    bool all_equal = true;
    for (std::size_t i = 0; i < sizeof first; ++i) {
        if (first[i] != 0) any_nonzero = true;
        if (first[i] != second[i]) all_equal = false;
    }
    EXPECT_TRUE(any_nonzero);
    EXPECT_FALSE(all_equal);
    EXPECT_EQ(hrt_rng_bytes(nullptr, 0), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_rng_bytes(nullptr, 1), HRT_CRYPTO_ERR_INVALID);
}
