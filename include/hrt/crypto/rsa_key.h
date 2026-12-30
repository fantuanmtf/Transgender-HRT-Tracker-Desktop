#pragma once

#include <stddef.h>
#include <stdint.h>

#include "hrt/crypto/bigint_add_sub.h"
#include "hrt/crypto/bigint_divmod.h"
#include "hrt/crypto/bigint_limbs.h"
#include "hrt/crypto/bigint_modexp.h"
#include "hrt/crypto/bigint_mul.h"
#include "hrt/crypto/status.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HRT_RSA_MODULUS_BYTES 512
#define HRT_RSA_PRIME_BYTES 256
#define HRT_RSA_PUBLIC_EXPONENT 65537U

typedef struct hrt_rsa_public_key {
    uint8_t n[HRT_RSA_MODULUS_BYTES];
    uint32_t e;
} hrt_rsa_public_key;

typedef struct hrt_rsa_private_key {
    uint8_t n[HRT_RSA_MODULUS_BYTES];
    uint32_t e;
    uint8_t d[HRT_RSA_MODULUS_BYTES];
    uint8_t p[HRT_RSA_PRIME_BYTES];
    uint8_t q[HRT_RSA_PRIME_BYTES];
} hrt_rsa_private_key;

static inline hrt_status hrt_rsa_validate_public(const hrt_rsa_public_key* key) {
    if (key == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (key->e != HRT_RSA_PUBLIC_EXPONENT) return HRT_CRYPTO_ERR_INVALID;
    if ((key->n[0] & 0x80U) == 0) return HRT_CRYPTO_ERR_INVALID;
    if ((key->n[HRT_RSA_MODULUS_BYTES - 1] & 1U) == 0) return HRT_CRYPTO_ERR_INVALID;
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_rsa_detail_check_inverse(uint32_t e, const hrt_bigint* d,
                                                       const hrt_bigint* p_minus_one) {
    hrt_bigint quotient{};
    hrt_bigint d_mod{};
    hrt_status status = hrt_bigint_divmod(&quotient, &d_mod, d, p_minus_one);
    if (status != HRT_CRYPTO_OK) return status;
    hrt_bigint e_big{};
    hrt_bigint_set_u32(&e_big, e);
    hrt_bigint product{};
    status = hrt_bigint_mul_mod(&product, &d_mod, &e_big, p_minus_one);
    if (status != HRT_CRYPTO_OK) return status;
    return hrt_bigint_is_one(&product) ? HRT_CRYPTO_OK : HRT_CRYPTO_ERR_INVALID;
}

static inline hrt_status hrt_rsa_validate_private(const hrt_rsa_private_key* key) {
    if (key == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (key->e != HRT_RSA_PUBLIC_EXPONENT) return HRT_CRYPTO_ERR_INVALID;
    if ((key->n[0] & 0x80U) == 0) return HRT_CRYPTO_ERR_INVALID;
    if ((key->n[HRT_RSA_MODULUS_BYTES - 1] & 1U) == 0) return HRT_CRYPTO_ERR_INVALID;
    if ((key->p[HRT_RSA_PRIME_BYTES - 1] & 1U) == 0) return HRT_CRYPTO_ERR_INVALID;
    if ((key->q[HRT_RSA_PRIME_BYTES - 1] & 1U) == 0) return HRT_CRYPTO_ERR_INVALID;

    hrt_bigint n{};
    hrt_bigint p{};
    hrt_bigint q{};
    hrt_bigint d{};
    if (hrt_bigint_from_be(&n, key->n, sizeof key->n) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_from_be(&p, key->p, sizeof key->p) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_from_be(&q, key->q, sizeof key->q) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_from_be(&d, key->d, sizeof key->d) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;

    hrt_bigint one{};
    hrt_bigint_set_u32(&one, 1);
    hrt_bigint two{};
    hrt_bigint_set_u32(&two, 2);
    if (hrt_bigint_compare(&p, &two) < 0 || hrt_bigint_compare(&q, &two) < 0) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_compare(&p, &q) == 0) return HRT_CRYPTO_ERR_INVALID;

    hrt_bigint_wide product{};
    if (hrt_bigint_mul_wide(&product, &p, &q) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
    for (size_t i = 0; i < HRT_BIGINT_LIMBS; ++i) {
        if (product.limbs[i] != n.limbs[i]) return HRT_CRYPTO_ERR_INVALID;
    }
    for (size_t i = HRT_BIGINT_LIMBS; i < HRT_BIGINT_WIDE_LIMBS; ++i) {
        if (product.limbs[i] != 0) return HRT_CRYPTO_ERR_INVALID;
    }

    hrt_bigint p_minus_one{};
    hrt_bigint q_minus_one{};
    uint32_t borrow = 0;
    if (hrt_bigint_sub(&p_minus_one, &p, &one, &borrow) != HRT_CRYPTO_OK || borrow != 0) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (hrt_bigint_sub(&q_minus_one, &q, &one, &borrow) != HRT_CRYPTO_OK || borrow != 0) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    hrt_status status = hrt_rsa_detail_check_inverse(key->e, &d, &p_minus_one);
    if (status != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;
    status = hrt_rsa_detail_check_inverse(key->e, &d, &q_minus_one);
    if (status != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INVALID;
    return HRT_CRYPTO_OK;
}

#ifdef __cplusplus
}
#endif
