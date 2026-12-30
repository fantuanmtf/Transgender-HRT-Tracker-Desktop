#ifndef HRT_CRYPTO_PBKDF2_H
#define HRT_CRYPTO_PBKDF2_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hrt/crypto/hmac.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HRT_PBKDF2_MAX_ITERATIONS 10000000U
#define HRT_PBKDF2_MAX_OUTPUT 64U

static inline hrt_status hrt_pbkdf2_hmac_sha256(uint8_t* out,
                                                const uint8_t* password,
                                                size_t password_len,
                                                const uint8_t* salt,
                                                size_t salt_len,
                                                uint32_t iterations,
                                                size_t out_len) {
    if (!out || (!password && password_len > 0) || (!salt && salt_len > 0)) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (iterations == 0 || iterations > HRT_PBKDF2_MAX_ITERATIONS) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (out_len == 0 || out_len > HRT_PBKDF2_MAX_OUTPUT) return HRT_CRYPTO_ERR_INVALID;

    hrt_hmac_sha256_ctx base;
    hrt_status status = hrt_hmac_sha256_init(&base, password, password_len);
    if (status != HRT_CRYPTO_OK) return status;

    const uint32_t blocks = (uint32_t)((out_len + 31U) / 32U);
    size_t written = 0;
    for (uint32_t block = 1; block <= blocks; ++block) {
        uint8_t counter[4];
        counter[0] = (uint8_t)(block >> 24);
        counter[1] = (uint8_t)(block >> 16);
        counter[2] = (uint8_t)(block >> 8);
        counter[3] = (uint8_t)block;

        hrt_hmac_sha256_ctx ctx = base;
        uint8_t u[32];
        uint8_t t[32];
        status = hrt_hmac_sha256_update(&ctx, salt, salt_len);
        if (status == HRT_CRYPTO_OK) {
            status = hrt_hmac_sha256_update(&ctx, counter, sizeof counter);
        }
        if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha256_final(&ctx, u);
        hrt_secure_zero(&ctx, sizeof ctx);
        if (status != HRT_CRYPTO_OK) break;
        memcpy(t, u, sizeof t);

        for (uint32_t i = 1; i < iterations && status == HRT_CRYPTO_OK; ++i) {
            ctx = base;
            status = hrt_hmac_sha256_update(&ctx, u, sizeof u);
            if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha256_final(&ctx, u);
            hrt_secure_zero(&ctx, sizeof ctx);
            for (size_t j = 0; j < sizeof t; ++j) t[j] = (uint8_t)(t[j] ^ u[j]);
        }
        if (status != HRT_CRYPTO_OK) {
            hrt_secure_zero(u, sizeof u);
            hrt_secure_zero(t, sizeof t);
            break;
        }
        size_t take = out_len - written;
        if (take > sizeof t) take = sizeof t;
        memcpy(out + written, t, take);
        written += take;
        hrt_secure_zero(u, sizeof u);
        hrt_secure_zero(t, sizeof t);
    }
    hrt_secure_zero(&base, sizeof base);
    return status;
}

static inline hrt_status hrt_pbkdf2_hmac_sha512(uint8_t* out,
                                                const uint8_t* password,
                                                size_t password_len,
                                                const uint8_t* salt,
                                                size_t salt_len,
                                                uint32_t iterations,
                                                size_t out_len) {
    if (!out || (!password && password_len > 0) || (!salt && salt_len > 0)) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (iterations == 0 || iterations > HRT_PBKDF2_MAX_ITERATIONS) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (out_len == 0 || out_len > HRT_PBKDF2_MAX_OUTPUT) return HRT_CRYPTO_ERR_INVALID;

    hrt_hmac_sha512_ctx base;
    hrt_status status = hrt_hmac_sha512_init(&base, password, password_len);
    if (status != HRT_CRYPTO_OK) return status;

    const uint32_t blocks = (uint32_t)((out_len + 63U) / 64U);
    size_t written = 0;
    for (uint32_t block = 1; block <= blocks; ++block) {
        uint8_t counter[4];
        counter[0] = (uint8_t)(block >> 24);
        counter[1] = (uint8_t)(block >> 16);
        counter[2] = (uint8_t)(block >> 8);
        counter[3] = (uint8_t)block;

        hrt_hmac_sha512_ctx ctx = base;
        uint8_t u[64];
        uint8_t t[64];
        status = hrt_hmac_sha512_update(&ctx, salt, salt_len);
        if (status == HRT_CRYPTO_OK) {
            status = hrt_hmac_sha512_update(&ctx, counter, sizeof counter);
        }
        if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha512_final(&ctx, u);
        hrt_secure_zero(&ctx, sizeof ctx);
        if (status != HRT_CRYPTO_OK) break;
        memcpy(t, u, sizeof t);

        for (uint32_t i = 1; i < iterations && status == HRT_CRYPTO_OK; ++i) {
            ctx = base;
            status = hrt_hmac_sha512_update(&ctx, u, sizeof u);
            if (status == HRT_CRYPTO_OK) status = hrt_hmac_sha512_final(&ctx, u);
            hrt_secure_zero(&ctx, sizeof ctx);
            for (size_t j = 0; j < sizeof t; ++j) t[j] = (uint8_t)(t[j] ^ u[j]);
        }
        if (status != HRT_CRYPTO_OK) {
            hrt_secure_zero(u, sizeof u);
            hrt_secure_zero(t, sizeof t);
            break;
        }
        size_t take = out_len - written;
        if (take > sizeof t) take = sizeof t;
        memcpy(out + written, t, take);
        written += take;
        hrt_secure_zero(u, sizeof u);
        hrt_secure_zero(t, sizeof t);
    }
    hrt_secure_zero(&base, sizeof base);
    return status;
}

#ifdef __cplusplus
}
#endif

#endif
