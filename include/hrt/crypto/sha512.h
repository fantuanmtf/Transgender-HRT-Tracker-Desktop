#ifndef HRT_CRYPTO_SHA512_H
#define HRT_CRYPTO_SHA512_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hrt/crypto/endian.h"
#include "hrt/crypto/status.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hrt_sha512_ctx {
    uint64_t state[8];
    uint64_t bitlen_high;
    uint64_t bitlen_low;
    uint8_t buffer[128];
    size_t buffer_len;
} hrt_sha512_ctx;

static inline uint64_t hrt_sha512_rotr(uint64_t x, unsigned n) {
    return (x >> n) | (x << (64U - n));
}

static inline void hrt_sha512_transform(hrt_sha512_ctx* ctx, const uint8_t block[128]) {
    static const uint64_t k[80] = {
        UINT64_C(0x428a2f98d728ae22), UINT64_C(0x7137449123ef65cd),
        UINT64_C(0xb5c0fbcfec4d3b2f), UINT64_C(0xe9b5dba58189dbbc),
        UINT64_C(0x3956c25bf348b538), UINT64_C(0x59f111f1b605d019),
        UINT64_C(0x923f82a4af194f9b), UINT64_C(0xab1c5ed5da6d8118),
        UINT64_C(0xd807aa98a3030242), UINT64_C(0x12835b0145706fbe),
        UINT64_C(0x243185be4ee4b28c), UINT64_C(0x550c7dc3d5ffb4e2),
        UINT64_C(0x72be5d74f27b896f), UINT64_C(0x80deb1fe3b1696b1),
        UINT64_C(0x9bdc06a725c71235), UINT64_C(0xc19bf174cf692694),
        UINT64_C(0xe49b69c19ef14ad2), UINT64_C(0xefbe4786384f25e3),
        UINT64_C(0x0fc19dc68b8cd5b5), UINT64_C(0x240ca1cc77ac9c65),
        UINT64_C(0x2de92c6f592b0275), UINT64_C(0x4a7484aa6ea6e483),
        UINT64_C(0x5cb0a9dcbd41fbd4), UINT64_C(0x76f988da831153b5),
        UINT64_C(0x983e5152ee66dfab), UINT64_C(0xa831c66d2db43210),
        UINT64_C(0xb00327c898fb213f), UINT64_C(0xbf597fc7beef0ee4),
        UINT64_C(0xc6e00bf33da88fc2), UINT64_C(0xd5a79147930aa725),
        UINT64_C(0x06ca6351e003826f), UINT64_C(0x142929670a0e6e70),
        UINT64_C(0x27b70a8546d22ffc), UINT64_C(0x2e1b21385c26c926),
        UINT64_C(0x4d2c6dfc5ac42aed), UINT64_C(0x53380d139d95b3df),
        UINT64_C(0x650a73548baf63de), UINT64_C(0x766a0abb3c77b2a8),
        UINT64_C(0x81c2c92e47edaee6), UINT64_C(0x92722c851482353b),
        UINT64_C(0xa2bfe8a14cf10364), UINT64_C(0xa81a664bbc423001),
        UINT64_C(0xc24b8b70d0f89791), UINT64_C(0xc76c51a30654be30),
        UINT64_C(0xd192e819d6ef5218), UINT64_C(0xd69906245565a910),
        UINT64_C(0xf40e35855771202a), UINT64_C(0x106aa07032bbd1b8),
        UINT64_C(0x19a4c116b8d2d0c8), UINT64_C(0x1e376c085141ab53),
        UINT64_C(0x2748774cdf8eeb99), UINT64_C(0x34b0bcb5e19b48a8),
        UINT64_C(0x391c0cb3c5c95a63), UINT64_C(0x4ed8aa4ae3418acb),
        UINT64_C(0x5b9cca4f7763e373), UINT64_C(0x682e6ff3d6b2b8a3),
        UINT64_C(0x748f82ee5defb2fc), UINT64_C(0x78a5636f43172f60),
        UINT64_C(0x84c87814a1f0ab72), UINT64_C(0x8cc702081a6439ec),
        UINT64_C(0x90befffa23631e28), UINT64_C(0xa4506cebde82bde9),
        UINT64_C(0xbef9a3f7b2c67915), UINT64_C(0xc67178f2e372532b),
        UINT64_C(0xca273eceea26619c), UINT64_C(0xd186b8c721c0c207),
        UINT64_C(0xeada7dd6cde0eb1e), UINT64_C(0xf57d4f7fee6ed178),
        UINT64_C(0x06f067aa72176fba), UINT64_C(0x0a637dc5a2c898a6),
        UINT64_C(0x113f9804bef90dae), UINT64_C(0x1b710b35131c471b),
        UINT64_C(0x28db77f523047d84), UINT64_C(0x32caab7b40c72493),
        UINT64_C(0x3c9ebe0a15c9bebc), UINT64_C(0x431d67c49c100d4c),
        UINT64_C(0x4cc5d4becb3e42b6), UINT64_C(0x597f299cfc657e2a),
        UINT64_C(0x5fcb6fab3ad6faec), UINT64_C(0x6c44198c4a475817)
    };
    uint64_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = hrt_load_be64(block + (size_t)i * 8U);
    for (int i = 16; i < 80; ++i) {
        uint64_t s0 = hrt_sha512_rotr(w[i - 15], 1) ^ hrt_sha512_rotr(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = hrt_sha512_rotr(w[i - 2], 19) ^ hrt_sha512_rotr(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint64_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint64_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 80; ++i) {
        uint64_t s1 = hrt_sha512_rotr(e, 14) ^ hrt_sha512_rotr(e, 18) ^ hrt_sha512_rotr(e, 41);
        uint64_t ch = (e & f) ^ ((~e) & g);
        uint64_t temp1 = h + s1 + ch + k[i] + w[i];
        uint64_t s0 = hrt_sha512_rotr(a, 28) ^ hrt_sha512_rotr(a, 34) ^ hrt_sha512_rotr(a, 39);
        uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint64_t temp2 = s0 + maj;
        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static inline hrt_status hrt_sha512_init(hrt_sha512_ctx* ctx) {
    if (ctx == NULL) return HRT_CRYPTO_ERR_INVALID;
    ctx->state[0] = UINT64_C(0x6a09e667f3bcc908); ctx->state[1] = UINT64_C(0xbb67ae8584caa73b);
    ctx->state[2] = UINT64_C(0x3c6ef372fe94f82b); ctx->state[3] = UINT64_C(0xa54ff53a5f1d36f1);
    ctx->state[4] = UINT64_C(0x510e527fade682d1); ctx->state[5] = UINT64_C(0x9b05688c2b3e6c1f);
    ctx->state[6] = UINT64_C(0x1f83d9abfb41bd6b); ctx->state[7] = UINT64_C(0x5be0cd19137e2179);
    ctx->bitlen_high = 0;
    ctx->bitlen_low = 0;
    ctx->buffer_len = 0;
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_sha512_update(hrt_sha512_ctx* ctx, const uint8_t* data, size_t len) {
    if (ctx == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (data == NULL && len > 0) return HRT_CRYPTO_ERR_INVALID;
    uint64_t bits = (uint64_t)len << 3;
    ctx->bitlen_high += (uint64_t)len >> 61;
    ctx->bitlen_low += bits;
    if (ctx->bitlen_low < bits) ctx->bitlen_high += 1;
    while (len > 0) {
        size_t take = 128U - ctx->buffer_len;
        if (take > len) take = len;
        memcpy(ctx->buffer + ctx->buffer_len, data, take);
        ctx->buffer_len += take;
        data += take;
        len -= take;
        if (ctx->buffer_len == 128U) {
            hrt_sha512_transform(ctx, ctx->buffer);
            ctx->buffer_len = 0;
        }
    }
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_sha512_final(hrt_sha512_ctx* ctx, uint8_t out[64]) {
    if (ctx == NULL || out == NULL) return HRT_CRYPTO_ERR_INVALID;
    uint64_t high = ctx->bitlen_high;
    uint64_t low = ctx->bitlen_low;
    size_t i = ctx->buffer_len;
    ctx->buffer[i++] = 0x80U;
    if (i > 112U) {
        while (i < 128U) ctx->buffer[i++] = 0;
        hrt_sha512_transform(ctx, ctx->buffer);
        i = 0;
    }
    while (i < 112U) ctx->buffer[i++] = 0;
    hrt_store_be64(ctx->buffer + 112, high);
    hrt_store_be64(ctx->buffer + 120, low);
    hrt_sha512_transform(ctx, ctx->buffer);
    for (int j = 0; j < 8; ++j) hrt_store_be64(out + (size_t)j * 8U, ctx->state[j]);
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_sha512(uint8_t out[64], const uint8_t* data, size_t len) {
    hrt_sha512_ctx ctx;
    hrt_status s = hrt_sha512_init(&ctx);
    if (s != HRT_CRYPTO_OK) return s;
    s = hrt_sha512_update(&ctx, data, len);
    if (s != HRT_CRYPTO_OK) return s;
    return hrt_sha512_final(&ctx, out);
}

#ifdef __cplusplus
}
#endif

#endif
