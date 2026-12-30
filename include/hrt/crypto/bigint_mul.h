#ifndef HRT_CRYPTO_BIGINT_MUL_H
#define HRT_CRYPTO_BIGINT_MUL_H

#include "hrt/crypto/bigint_limbs.h"

#ifdef __cplusplus
extern "C" {
#endif

// Schoolbook multiplication into a fixed 256-limb (8192-bit) result.
static inline hrt_status hrt_bigint_mul_wide(hrt_bigint_wide* out,
                                             const hrt_bigint* a,
                                             const hrt_bigint* b) {
    if (out == NULL || a == NULL || b == NULL) return HRT_CRYPTO_ERR_INVALID;
    memset(out->limbs, 0, sizeof out->limbs);
    const size_t len_a = hrt_bigint_limb_len(a);
    const size_t len_b = hrt_bigint_limb_len(b);
    for (size_t i = 0U; i < len_a; ++i) {
        uint64_t carry = 0U;
        for (size_t j = 0U; j < len_b; ++j) {
            const uint64_t cur = (uint64_t)out->limbs[i + j] +
                                 (uint64_t)a->limbs[i] * (uint64_t)b->limbs[j] + carry;
            out->limbs[i + j] = (uint32_t)cur;
            carry = cur >> 32U;
        }
        size_t pos = i + len_b;
        while (carry != 0U && pos < HRT_BIGINT_WIDE_LIMBS) {
            const uint64_t cur = (uint64_t)out->limbs[pos] + carry;
            out->limbs[pos] = (uint32_t)cur;
            carry = cur >> 32U;
            ++pos;
        }
        if (carry != 0U) return HRT_CRYPTO_ERR_OVERFLOW;
    }
    return HRT_CRYPTO_OK;
}

#ifdef __cplusplus
}
#endif

#endif
