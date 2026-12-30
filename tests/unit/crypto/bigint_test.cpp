#include <cstdint>
#include <cstring>
#include <string>

#include "hrt/crypto/bigint_add_sub.h"
#include "hrt/crypto/bigint_divmod.h"
#include "hrt/crypto/bigint_limbs.h"
#include "hrt/crypto/bigint_modexp.h"
#include "hrt/crypto/bigint_mul.h"
#include "support/test.h"

namespace {
std::uint8_t hex_nibble(char c) {
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
    return 0;
}
hrt_bigint parse_hex(const std::string& hex) {
    std::string padded = hex.size() % 2 == 0 ? hex : "0" + hex;
    std::uint8_t bytes[512] = {};
    const std::size_t n = padded.size() / 2;
    for (std::size_t i = 0; i < n; ++i) {
        bytes[i] = static_cast<std::uint8_t>((hex_nibble(padded[2 * i]) << 4) |
                                             hex_nibble(padded[2 * i + 1]));
    }
    hrt_bigint value{};
    EXPECT_EQ(hrt_bigint_from_be(&value, bytes, n), HRT_CRYPTO_OK);
    return value;
}
std::string hex_of(const hrt_bigint& value, std::size_t bytes = 512) {
    std::uint8_t out[512] = {};
    EXPECT_EQ(hrt_bigint_to_be(&value, out, bytes), HRT_CRYPTO_OK);
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text;
    text.reserve(bytes * 2);
    for (std::size_t i = 0; i < bytes; ++i) {
        text.push_back(kHex[out[i] >> 4]);
        text.push_back(kHex[out[i] & 0x0fU]);
    }
    return text;
}
hrt_bigint make_small(std::uint32_t value) {
    hrt_bigint out{};
    out.limbs[0] = value;
    return out;
}
}  // namespace

TEST(bigint_byte_roundtrip_and_width_checks) {
    const std::uint8_t bytes[5] = {0x01, 0x23, 0x45, 0x67, 0x89};
    hrt_bigint value{};
    EXPECT_EQ(hrt_bigint_from_be(&value, bytes, sizeof bytes), HRT_CRYPTO_OK);
    EXPECT_EQ(value.limbs[0], 0x23456789U);
    EXPECT_EQ(value.limbs[1], 0x00000001U);
    std::uint8_t out[5] = {};
    EXPECT_EQ(hrt_bigint_to_be(&value, out, sizeof out), HRT_CRYPTO_OK);
    EXPECT_EQ(std::memcmp(bytes, out, sizeof bytes), 0);
    std::uint8_t too_small[4] = {};
    EXPECT_EQ(hrt_bigint_to_be(&value, too_small, sizeof too_small), HRT_CRYPTO_ERR_OVERFLOW);
    std::uint8_t too_many[513] = {};
    EXPECT_EQ(hrt_bigint_from_be(&value, too_many, sizeof too_many), HRT_CRYPTO_ERR_INVALID);
    std::uint8_t empty[1] = {};
    EXPECT_EQ(hrt_bigint_from_be(&value, empty, 0), HRT_CRYPTO_OK);
    EXPECT_TRUE(hrt_bigint_is_zero(&value));
}

TEST(bigint_compare_zero_one_and_limb_order) {
    hrt_bigint zero{};
    hrt_bigint one = make_small(1);
    hrt_bigint big = parse_hex("100000000");
    EXPECT_TRUE(hrt_bigint_is_zero(&zero));
    EXPECT_TRUE(hrt_bigint_is_one(&one));
    EXPECT_FALSE(hrt_bigint_is_one(&zero));
    EXPECT_TRUE(hrt_bigint_compare(&zero, &one) < 0);
    EXPECT_TRUE(hrt_bigint_compare(&one, &zero) > 0);
    EXPECT_EQ(hrt_bigint_compare(&big, &big), 0);
    EXPECT_EQ(hrt_bigint_limb_len(&big), 2U);
    EXPECT_EQ(big.limbs[1], 1U);
    EXPECT_EQ(big.limbs[0], 0U);
}

TEST(bigint_add_sub_and_borrow) {
    const hrt_bigint a = parse_hex("ffffffff");
    const hrt_bigint one = make_small(1);
    hrt_bigint sum{};
    EXPECT_EQ(hrt_bigint_add(&sum, &a, &one), HRT_CRYPTO_OK);
    EXPECT_EQ(hex_of(sum, 8), std::string("0000000100000000"));
    hrt_bigint max_value{};
    for (std::uint32_t& limb : max_value.limbs) limb = 0xffffffffU;
    EXPECT_EQ(hrt_bigint_add(&sum, &max_value, &one), HRT_CRYPTO_ERR_OVERFLOW);

    hrt_bigint five = make_small(5);
    hrt_bigint three = make_small(3);
    hrt_bigint difference{};
    std::uint32_t borrow = 1;
    EXPECT_EQ(hrt_bigint_sub(&difference, &five, &three, &borrow), HRT_CRYPTO_OK);
    EXPECT_EQ(difference.limbs[0], 2U);
    EXPECT_EQ(borrow, 0U);
    EXPECT_EQ(hrt_bigint_sub(&difference, &three, &five, &borrow), HRT_CRYPTO_OK);
    EXPECT_EQ(borrow, 1U);
    EXPECT_EQ(difference.limbs[0], static_cast<std::uint32_t>(-2));
}

TEST(bigint_multiply_2048_by_2048_exact) {
    hrt_bigint a{};
    for (std::size_t i = 0; i < 64; ++i) a.limbs[i] = 0xffffffffU;
    hrt_bigint_wide product{};
    EXPECT_EQ(hrt_bigint_mul_wide(&product, &a, &a), HRT_CRYPTO_OK);
    EXPECT_EQ(product.limbs[0], 1U);
    for (std::size_t i = 1; i < 64; ++i) EXPECT_EQ(product.limbs[i], 0U);
    EXPECT_EQ(product.limbs[64], 0xfffffffeU);
    for (std::size_t i = 65; i < 128; ++i) EXPECT_EQ(product.limbs[i], 0xffffffffU);
    for (std::size_t i = 128; i < HRT_BIGINT_WIDE_LIMBS; ++i) EXPECT_EQ(product.limbs[i], 0U);
}

TEST(bigint_divmod_small_and_full_width) {
    hrt_bigint q{};
    hrt_bigint r{};
    const hrt_bigint n1000 = make_small(1000);
    const hrt_bigint d7 = make_small(7);
    EXPECT_EQ(hrt_bigint_divmod(&q, &r, &n1000, &d7), HRT_CRYPTO_OK);
    EXPECT_EQ(q.limbs[0], 142U);
    EXPECT_EQ(r.limbs[0], 6U);

    hrt_bigint max_value{};
    for (std::uint32_t& limb : max_value.limbs) limb = 0xffffffffU;
    const hrt_bigint three = make_small(3);
    EXPECT_EQ(hrt_bigint_divmod(&q, &r, &max_value, &three), HRT_CRYPTO_OK);
    for (std::uint32_t limb : q.limbs) EXPECT_EQ(limb, 0x55555555U);
    EXPECT_TRUE(hrt_bigint_is_zero(&r));

    const hrt_bigint zero{};
    EXPECT_EQ(hrt_bigint_divmod(&q, &r, &n1000, &zero), HRT_CRYPTO_ERR_INVALID);
    EXPECT_EQ(hrt_bigint_divmod(&q, &r, &d7, &n1000), HRT_CRYPTO_OK);
    EXPECT_TRUE(hrt_bigint_is_zero(&q));
    EXPECT_EQ(r.limbs[0], 7U);
}

TEST(bigint_modexp_small_even_odd_and_edges) {
    hrt_bigint out{};
    const hrt_bigint two = make_small(2);
    const hrt_bigint ten = make_small(10);
    const hrt_bigint thousand = make_small(1000);
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &ten, &thousand), HRT_CRYPTO_OK);
    EXPECT_EQ(out.limbs[0], 24U);

    const hrt_bigint five = make_small(5);
    const hrt_bigint three = make_small(3);
    const hrt_bigint thirteen = make_small(13);
    EXPECT_EQ(hrt_bigint_modexp(&out, &five, &three, &thirteen), HRT_CRYPTO_OK);
    EXPECT_EQ(out.limbs[0], 8U);

    const hrt_bigint seven = make_small(7);
    const hrt_bigint zero = make_small(0);
    const hrt_bigint one = make_small(1);
    EXPECT_EQ(hrt_bigint_modexp(&out, &zero, &zero, &seven), HRT_CRYPTO_OK);
    EXPECT_EQ(out.limbs[0], 1U);
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &ten, &one), HRT_CRYPTO_OK);
    EXPECT_TRUE(hrt_bigint_is_zero(&out));
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &ten, &zero), HRT_CRYPTO_ERR_INVALID);
}

TEST(bigint_modexp_4096_bit_modulus_vectors) {
    hrt_bigint modulus{};
    for (std::uint32_t& limb : modulus.limbs) limb = 0xffffffffU;  // 2^4096 - 1
    const hrt_bigint two = make_small(2);
    hrt_bigint exp = parse_hex("1000");  // 4096
    hrt_bigint out{};
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &exp, &modulus), HRT_CRYPTO_OK);
    EXPECT_TRUE(hrt_bigint_is_one(&out));

    exp = parse_hex("1fff");  // 8191
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &exp, &modulus), HRT_CRYPTO_OK);
    hrt_bigint expected{};
    expected.limbs[127] = 0x80000000U;
    EXPECT_EQ(hrt_bigint_compare(&out, &expected), 0);

    exp = parse_hex("10001");  // 65537 = 16 * 4096 + 1
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &exp, &modulus), HRT_CRYPTO_OK);
    EXPECT_EQ(hrt_bigint_compare(&out, &two), 0);

    exp = parse_hex("100000000");  // 2^32, divisible by 4096
    EXPECT_EQ(hrt_bigint_modexp(&out, &two, &exp, &modulus), HRT_CRYPTO_OK);
    EXPECT_TRUE(hrt_bigint_is_one(&out));
}
