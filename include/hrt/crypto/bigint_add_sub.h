#ifndef HRT_CRYPTO_BIGINT_ADD_SUB_H
#define HRT_CRYPTO_BIGINT_ADD_SUB_H

#include "hrt/crypto/bigint_limbs.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline hrt_status hrt_bigint_add(hrt_bigint* out, const hrt_bigint* a, const hrt_bigint* b) {
    if (out == NULL || a == NULL || b == NULL) return HRT_CRYPTO_ERR_INVALID;
    uint64_t carry = 0U;
    for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) {
        const uint64_t sum = (uint64_t)a->limbs[i] + (uint64_t)b->limbs[i] + carry;
        out->limbs[i] = (uint32_t)sum;
        carry = sum >> 32U;
    }
    return carry != 0U ? HRT_CRYPTO_ERR_OVERFLOW : HRT_CRYPTO_OK;
}

static inline hrt_status hrt_bigint_sub(hrt_bigint* out, const hrt_bigint* a,
                                        const hrt_bigint* b, uint32_t* borrow_out) {
    if (out == NULL || a == NULL || b == NULL || borrow_out == NULL) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    uint64_t borrow = 0U;
    for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) {
        const uint64_t sub = (uint64_t)b->limbs[i] + borrow;
        const uint64_t av = (uint64_t)a->limbs[i];
        out->limbs[i] = (uint32_t)(av - sub);
        borrow = av < sub ? 1U : 0U;
    }
    *borrow_out = (uint32_t)borrow;
    return HRT_CRYPTO_OK;
}

#ifdef __cplusplus
}
#endif

#endif
