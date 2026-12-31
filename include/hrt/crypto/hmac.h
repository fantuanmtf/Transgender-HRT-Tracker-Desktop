#ifndef HRT_CRYPTO_HMAC_H
#define HRT_CRYPTO_HMAC_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hrt/crypto/sha256.h"
#include "hrt/crypto/sha512.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hrt_hmac_sha256_ctx {
    hrt_sha256_ctx inner;
    hrt_sha256_ctx outer;
} hrt_hmac_sha256_ctx;

static inline hrt_status hrt_hmac_sha256_init(hrt_hmac_sha256_ctx* ctx,
                                              const uint8_t* key,
                                              size_t key_len) {
    if (!ctx || (!key && key_len > 0)) return HRT_CRYPTO_ERR_INVALID;
    uint8_t key_block[64] = {0};
    uint8_t ipad[64];
    uint8_t opad[64];
    if (key_len > sizeof key_block) {
        (void)hrt_sha256(key_block, key, key_len);
    } else if (key_len > 0) {
        memcpy(key_block, key, key_len);
    }
    for (size_t i = 0; i < sizeof key_block; ++i) {
        ipad[i] = (uint8_t)(key_block[i] ^ 0x36U);
        opad[i] = (uint8_t)(key_block[i] ^ 0x5cU);
    }
    hrt_sha256_init(&ctx->inner);
    (void)hrt_sha256_update(&ctx->inner, ipad, sizeof ipad);
    hrt_sha256_init(&ctx->outer);
    (void)hrt_sha256_update(&ctx->outer, opad, sizeof opad);
    hrt_secure_zero(key_block, sizeof key_block);
    hrt_secure_zero(ipad, sizeof ipad);
    hrt_secure_zero(opad, sizeof opad);
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_hmac_sha256_update(hrt_hmac_sha256_ctx* ctx,
                                                const uint8_t* data,
                                                size_t data_len) {
    if (!ctx || (!data && data_len > 0)) return HRT_CRYPTO_ERR_INVALID;
    return hrt_sha256_update(&ctx->inner, data, data_len);
}

static inline hrt_status hrt_hmac_sha256_final(hrt_hmac_sha256_ctx* ctx, uint8_t out[32]) {
    if (!ctx || !out) return HRT_CRYPTO_ERR_INVALID;
    uint8_t inner_digest[32];
    hrt_sha256_ctx inner_copy = ctx->inner;
    hrt_status status = hrt_sha256_final(&inner_copy, inner_digest);
    if (status != HRT_CRYPTO_OK) {
        hrt_secure_zero(inner_digest, sizeof inner_digest);
        return status;
    }
    hrt_sha256_ctx outer_copy = ctx->outer;
    status = hrt_sha256_update(&outer_copy, inner_digest, sizeof inner_digest);
    if (status == HRT_CRYPTO_OK) status = hrt_sha256_final(&outer_copy, out);
    hrt_secure_zero(inner_digest, sizeof inner_digest);
    hrt_secure_zero(&inner_copy, sizeof inner_copy);
    hrt_secure_zero(&outer_copy, sizeof outer_copy);
    return status;
}

static inline hrt_status hrt_hmac_sha256(uint8_t out[32],
                                         const uint8_t* key,
                                         size_t key_len,
                                         const uint8_t* data,
                                         size_t data_len) {
    if (!out) return HRT_CRYPTO_ERR_INVALID;
    hrt_hmac_sha256_ctx ctx;
    hrt_status status = hrt_hmac_sha256_init(&ctx, key, key_len);
    if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha256_update(&ctx, data, data_len);
    if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha256_final(&ctx, out);
    hrt_secure_zero(&ctx, sizeof ctx);
    return status;
}

typedef struct hrt_hmac_sha512_ctx {
    hrt_sha512_ctx inner;
    hrt_sha512_ctx outer;
} hrt_hmac_sha512_ctx;

static inline hrt_status hrt_hmac_sha512_init(hrt_hmac_sha512_ctx* ctx,
                                              const uint8_t* key,
                                              size_t key_len) {
    if (!ctx || (!key && key_len > 0)) return HRT_CRYPTO_ERR_INVALID;
    uint8_t key_block[128] = {0};
    uint8_t ipad[128];
    uint8_t opad[128];
    if (key_len > sizeof key_block) {
        (void)hrt_sha512(key_block, key, key_len);
    } else if (key_len > 0) {
        memcpy(key_block, key, key_len);
    }
    for (size_t i = 0; i < sizeof key_block; ++i) {
        ipad[i] = (uint8_t)(key_block[i] ^ 0x36U);
        opad[i] = (uint8_t)(key_block[i] ^ 0x5cU);
    }
    hrt_sha512_init(&ctx->inner);
    (void)hrt_sha512_update(&ctx->inner, ipad, sizeof ipad);
    hrt_sha512_init(&ctx->outer);
    (void)hrt_sha512_update(&ctx->outer, opad, sizeof opad);
    hrt_secure_zero(key_block, sizeof key_block);
    hrt_secure_zero(ipad, sizeof ipad);
    hrt_secure_zero(opad, sizeof opad);
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_hmac_sha512_update(hrt_hmac_sha512_ctx* ctx,
                                                const uint8_t* data,
                                                size_t data_len) {
    if (!ctx || (!data && data_len > 0)) return HRT_CRYPTO_ERR_INVALID;
    return hrt_sha512_update(&ctx->inner, data, data_len);
}

static inline hrt_status hrt_hmac_sha512_final(hrt_hmac_sha512_ctx* ctx, uint8_t out[64]) {
    if (!ctx || !out) return HRT_CRYPTO_ERR_INVALID;
    uint8_t inner_digest[64];
    hrt_sha512_ctx inner_copy = ctx->inner;
    hrt_status status = hrt_sha512_final(&inner_copy, inner_digest);
    if (status != HRT_CRYPTO_OK) {
        hrt_secure_zero(inner_digest, sizeof inner_digest);
        return status;
    }
    hrt_sha512_ctx outer_copy = ctx->outer;
    status = hrt_sha512_update(&outer_copy, inner_digest, sizeof inner_digest);
    if (status == HRT_CRYPTO_OK) status = hrt_sha512_final(&outer_copy, out);
    hrt_secure_zero(inner_digest, sizeof inner_digest);
    hrt_secure_zero(&inner_copy, sizeof inner_copy);
    hrt_secure_zero(&outer_copy, sizeof outer_copy);
    return status;
}

static inline hrt_status hrt_hmac_sha512(uint8_t out[64],
                                         const uint8_t* key,
                                         size_t key_len,
                                         const uint8_t* data,
                                         size_t data_len) {
    if (!out) return HRT_CRYPTO_ERR_INVALID;
    hrt_hmac_sha512_ctx ctx;
    hrt_status status = hrt_hmac_sha512_init(&ctx, key, key_len);
    if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha512_update(&ctx, data, data_len);
    if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha512_final(&ctx, out);
    hrt_secure_zero(&ctx, sizeof ctx);
    return status;
}

#ifdef __cplusplus
}
#endif

#endif
