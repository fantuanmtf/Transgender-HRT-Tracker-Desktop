#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hrt/crypto/bigint_limbs.h"
#include "hrt/crypto/bigint_modexp.h"
#include "hrt/crypto/rsa_key.h"
#include "hrt/crypto/sha256.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HRT_RSA_OAEP_SHA256_MAX_MESSAGE 190U
#define HRT_RSA_OAEP_SHA256_HASH_BYTES 32U

static inline hrt_status hrt_rsa_detail_mgf1_sha256(uint8_t* out, size_t out_len,
                                                     const uint8_t* seed, size_t seed_len) {
    if (out == NULL || (seed == NULL && seed_len != 0)) return HRT_CRYPTO_ERR_INVALID;
    if (seed_len >= HRT_RSA_MODULUS_BYTES) return HRT_CRYPTO_ERR_INVALID;
    uint8_t input[HRT_RSA_MODULUS_BYTES + 4];
    memcpy(input, seed, seed_len);
    uint8_t digest[32];
    for (size_t offset = 0; offset < out_len; offset += 32) {
        const uint32_t counter = (uint32_t)(offset / 32);
        input[seed_len] = (uint8_t)(counter >> 24);
        input[seed_len + 1] = (uint8_t)(counter >> 16);
        input[seed_len + 2] = (uint8_t)(counter >> 8);
        input[seed_len + 3] = (uint8_t)counter;
        hrt_status status = hrt_sha256(digest, input, seed_len + 4);
        if (status != HRT_CRYPTO_OK) return status;
        const size_t remaining = out_len - offset;
        const size_t take = remaining < sizeof digest ? remaining : sizeof digest;
        memcpy(out + offset, digest, take);
    }
    hrt_secure_zero(digest, sizeof digest);
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_rsa_oaep_encrypt(const hrt_rsa_public_key* pub,
                                               const uint8_t* message, size_t message_len,
                                               const uint8_t seed[32], uint8_t ciphertext[512]) {
    if (pub == NULL || ciphertext == NULL || seed == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (message == NULL && message_len != 0) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_rsa_validate_public(pub) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;
    if (message_len > HRT_RSA_OAEP_SHA256_MAX_MESSAGE) return HRT_CRYPTO_ERR_INVALID;

    const size_t k = HRT_RSA_MODULUS_BYTES;
    const size_t hlen = HRT_RSA_OAEP_SHA256_HASH_BYTES;
    const size_t db_len = k - hlen - 1;
    uint8_t db[512] = {0};
    uint8_t mask[512] = {0};
    uint8_t masked_db[512] = {0};
    uint8_t masked_seed[32] = {0};
    uint8_t em[512] = {0};

    static const uint8_t empty_label[1] = {0};
    uint8_t lhash[32] = {0};
    hrt_status status = hrt_sha256(lhash, empty_label, 0);
    if (status != HRT_CRYPTO_OK) return status;
    memcpy(db, lhash, hlen);
    const size_t delimiter = db_len - message_len - 1;
    db[delimiter] = 0x01;
    if (message_len != 0) memcpy(db + delimiter + 1, message, message_len);

    status = hrt_rsa_detail_mgf1_sha256(mask, db_len, seed, 32);
    if (status != HRT_CRYPTO_OK) return status;
    for (size_t i = 0; i < db_len; ++i) masked_db[i] = (uint8_t)(db[i] ^ mask[i]);
    status = hrt_rsa_detail_mgf1_sha256(mask, 32, masked_db, db_len);
    if (status != HRT_CRYPTO_OK) return status;
    for (size_t i = 0; i < 32; ++i) masked_seed[i] = (uint8_t)(seed[i] ^ mask[i]);

    em[0] = 0;
    memcpy(em + 1, masked_seed, 32);
    memcpy(em + 1 + 32, masked_db, db_len);

    hrt_bigint m;

    memset(&m, 0, sizeof m);
    hrt_bigint n;
    memset(&n, 0, sizeof n);
    hrt_bigint exponent;
    memset(&exponent, 0, sizeof exponent);
    hrt_bigint c;
    memset(&c, 0, sizeof c);
    if (hrt_bigint_from_be(&m, em, k) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
    if (hrt_bigint_from_be(&n, pub->n, sizeof pub->n) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
    hrt_bigint_set_u32(&exponent, pub->e);
    status = hrt_bigint_modexp(&c, &m, &exponent, &n);
    if (status != HRT_CRYPTO_OK) return status;
    status = hrt_bigint_to_be(&c, ciphertext, k);
    hrt_secure_zero(db, sizeof db);
    hrt_secure_zero(mask, sizeof mask);
    return status;
}

static inline hrt_status hrt_rsa_oaep_decrypt(const hrt_rsa_private_key* priv,
                                               const uint8_t ciphertext[512],
                                               uint8_t* out, size_t out_cap, size_t* out_len) {
    if (priv == NULL || ciphertext == NULL || out_len == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (out == NULL && out_cap != 0) return HRT_CRYPTO_ERR_INVALID;
    *out_len = 0;
    if (hrt_rsa_validate_private(priv) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;

    const size_t k = HRT_RSA_MODULUS_BYTES;
    const size_t hlen = HRT_RSA_OAEP_SHA256_HASH_BYTES;
    const size_t db_len = k - hlen - 1;
    hrt_bigint c;
    memset(&c, 0, sizeof c);
    hrt_bigint n;
    memset(&n, 0, sizeof n);
    hrt_bigint d;
    memset(&d, 0, sizeof d);
    hrt_bigint m;
    memset(&m, 0, sizeof m);
    if (hrt_bigint_from_be(&c, ciphertext, k) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
    if (hrt_bigint_from_be(&n, priv->n, sizeof priv->n) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
    if (hrt_bigint_from_be(&d, priv->d, sizeof priv->d) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
    if (hrt_bigint_compare(&c, &n) >= 0) return HRT_CRYPTO_ERR_AUTH;

    hrt_status status = hrt_bigint_modexp(&m, &c, &d, &n);
    if (status != HRT_CRYPTO_OK) return status;
    uint8_t em[512] = {0};
    status = hrt_bigint_to_be(&m, em, k);
    if (status != HRT_CRYPTO_OK) return status;
    if (em[0] != 0) return HRT_CRYPTO_ERR_AUTH;

    uint8_t seed[32] = {0};
    uint8_t mask[512] = {0};
    uint8_t db[512] = {0};
    status = hrt_rsa_detail_mgf1_sha256(mask, 32, em + 1 + 32, db_len);
    if (status != HRT_CRYPTO_OK) return status;
    for (size_t i = 0; i < 32; ++i) seed[i] = (uint8_t)(em[1 + i] ^ mask[i]);
    status = hrt_rsa_detail_mgf1_sha256(mask, db_len, seed, 32);
    if (status != HRT_CRYPTO_OK) return status;
    for (size_t i = 0; i < db_len; ++i) db[i] = (uint8_t)(em[1 + 32 + i] ^ mask[i]);

    static const uint8_t empty_label[1] = {0};
    uint8_t lhash[32] = {0};
    status = hrt_sha256(lhash, empty_label, 0);
    if (status != HRT_CRYPTO_OK) return status;
    if (!hrt_ct_equal(db, lhash, hlen)) return HRT_CRYPTO_ERR_AUTH;

    size_t delimiter = 0;
    int found = 0;
    for (size_t i = hlen; i < db_len; ++i) {
        if (db[i] == 0) continue;
        if (db[i] == 0x01) {
            delimiter = i;
            found = 1;
        }
        break;
    }
    if (!found) return HRT_CRYPTO_ERR_AUTH;
    const size_t message_len = db_len - delimiter - 1;
    if (message_len > out_cap) return HRT_CRYPTO_ERR_OVERFLOW;
    if (message_len != 0) memcpy(out, db + delimiter + 1, message_len);
    *out_len = message_len;
    hrt_secure_zero(seed, sizeof seed);
    hrt_secure_zero(mask, sizeof mask);
    hrt_secure_zero(db, sizeof db);
    return HRT_CRYPTO_OK;
}

#ifdef __cplusplus
}
#endif
