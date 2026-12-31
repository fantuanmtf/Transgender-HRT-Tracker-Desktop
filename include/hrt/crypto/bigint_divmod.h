#ifndef HRT_CRYPTO_BIGINT_DIVMOD_H
#define HRT_CRYPTO_BIGINT_DIVMOD_H

#include "hrt/crypto/bigint_limbs.h"

#ifdef __cplusplus
extern "C" {
#endif

// Bitwise restoring division over the fixed 4096-bit domain. Bounded by bit_len(num).
static inline hrt_status hrt_bigint_divmod(hrt_bigint* quotient, hrt_bigint* remainder,
                                           const hrt_bigint* numerator,
                                           const hrt_bigint* denominator) {
    if (quotient == NULL || remainder == NULL || numerator == NULL || denominator == NULL) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (hrt_bigint_is_zero(denominator)) return HRT_CRYPTO_ERR_INVALID;
    hrt_bigint q;
    memset(&q, 0, sizeof q);
    uint32_t rem[HRT_BIGINT_LIMBS + 1U] = {0};
    const size_t bits = hrt_bigint_bit_len(numerator);
    for (size_t bit = bits; bit > 0U; --bit) {
        const size_t source_bit = bit - 1U;
        const uint32_t incoming =
            (numerator->limbs[source_bit / 32U] >> (source_bit % 32U)) & 1U;
        uint32_t carry = incoming;
        for (size_t i = 0U; i < HRT_BIGINT_LIMBS + 1U; ++i) {
            const uint32_t next = rem[i] >> 31U;
            rem[i] = (rem[i] << 1U) | carry;
            carry = next;
        }
        int ge = rem[HRT_BIGINT_LIMBS] != 0U;
        if (ge == 0) {
            ge = 1;
            for (size_t i = HRT_BIGINT_LIMBS; i > 0U; --i) {
                const uint32_t rv = rem[i - 1U];
                const uint32_t dv = denominator->limbs[i - 1U];
                if (rv > dv) {
                    ge = 1;
                    break;
                }
                if (rv < dv) {
                    ge = 0;
                    break;
                }
            }
        }
        if (ge != 0) {
            uint64_t borrow = 0U;
            for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) {
                const uint64_t sub = (uint64_t)denominator->limbs[i] + borrow;
                const uint64_t rv = (uint64_t)rem[i];
                rem[i] = (uint32_t)(rv - sub);
                borrow = rv < sub ? 1U : 0U;
            }
            const uint64_t high = (uint64_t)rem[HRT_BIGINT_LIMBS];
            rem[HRT_BIGINT_LIMBS] = (uint32_t)(high - borrow);
            q.limbs[source_bit / 32U] |= (uint32_t)1U << (source_bit % 32U);
        }
    }
    *quotient = q;
    memset(remainder, 0, sizeof *remainder);
    for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) remainder->limbs[i] = rem[i];
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_bigint_mod(hrt_bigint* out, const hrt_bigint* value,
                                        const hrt_bigint* modulus) {
    if (out == NULL || value == NULL || modulus == NULL) return HRT_CRYPTO_ERR_INVALID;
    hrt_bigint q;
    memset(&q, 0, sizeof q);
    hrt_bigint r;
    memset(&r, 0, sizeof r);
    const hrt_status status = hrt_bigint_divmod(&q, &r, value, modulus);
    if (status != HRT_CRYPTO_OK) return status;
    *out = r;
    return HRT_CRYPTO_OK;
}

#ifdef __cplusplus
}
#endif

#endif
