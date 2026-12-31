#ifndef HRT_CRYPTO_BIGINT_LIMBS_H
#define HRT_CRYPTO_BIGINT_LIMBS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hrt/crypto/status.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HRT_BIGINT_LIMBS 128U
#define HRT_BIGINT_WIDE_LIMBS 256U
#define HRT_BIGINT_MAX_BYTES (HRT_BIGINT_LIMBS * 4U)

typedef struct hrt_bigint {
    uint32_t limbs[HRT_BIGINT_LIMBS];
} hrt_bigint;

typedef struct hrt_bigint_wide {
    uint32_t limbs[HRT_BIGINT_WIDE_LIMBS];
} hrt_bigint_wide;

static inline void hrt_bigint_zero(hrt_bigint* value) {
    if (value != NULL) memset(value->limbs, 0, sizeof value->limbs);
}

static inline void hrt_bigint_set_u32(hrt_bigint* value, uint32_t word) {
    if (value == NULL) return;
    memset(value->limbs, 0, sizeof value->limbs);
    value->limbs[0] = word;
}

static inline int hrt_bigint_is_zero(const hrt_bigint* value) {
    if (value == NULL) return 1;
    for (size_t i = 0; i < HRT_BIGINT_LIMBS; ++i) {
        if (value->limbs[i] != 0U) return 0;
    }
    return 1;
}

static inline int hrt_bigint_is_one(const hrt_bigint* value) {
    if (value == NULL) return 0;
    if (value->limbs[0] != 1U) return 0;
    for (size_t i = 1; i < HRT_BIGINT_LIMBS; ++i) {
        if (value->limbs[i] != 0U) return 0;
    }
    return 1;
}

static inline size_t hrt_bigint_limb_len(const hrt_bigint* value) {
    if (value == NULL) return 0U;
    for (size_t i = HRT_BIGINT_LIMBS; i > 0U; --i) {
        if (value->limbs[i - 1U] != 0U) return i;
    }
    return 0U;
}

static inline size_t hrt_bigint_bit_len(const hrt_bigint* value) {
    const size_t limbs = hrt_bigint_limb_len(value);
    if (limbs == 0U) return 0U;
    uint32_t top = value->limbs[limbs - 1U];
    size_t bits = 0U;
    while (top != 0U) {
        top >>= 1U;
        ++bits;
    }
    return (limbs - 1U) * 32U + bits;
}

static inline int hrt_bigint_compare(const hrt_bigint* a, const hrt_bigint* b) {
    if (a == NULL || b == NULL) return 0;
    for (size_t i = HRT_BIGINT_LIMBS; i > 0U; --i) {
        const uint32_t av = a->limbs[i - 1U];
        const uint32_t bv = b->limbs[i - 1U];
        if (av > bv) return 1;
        if (av < bv) return -1;
    }
    return 0;
}

static inline hrt_status hrt_bigint_from_be(hrt_bigint* out, const uint8_t* bytes, size_t len) {
    if (out == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (len > HRT_BIGINT_MAX_BYTES) return HRT_CRYPTO_ERR_INVALID;
    if (len > 0U && bytes == NULL) return HRT_CRYPTO_ERR_INVALID;
    hrt_bigint_zero(out);
    for (size_t i = 0U; i < len; ++i) {
        const uint8_t byte = bytes[len - 1U - i];
        out->limbs[i / 4U] |= (uint32_t)byte << ((i % 4U) * 8U);
    }
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_bigint_to_be(const hrt_bigint* value, uint8_t* out, size_t len) {
    if (value == NULL || out == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (len == 0U || len > HRT_BIGINT_MAX_BYTES) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_bit_len(value) > len * 8U) return HRT_CRYPTO_ERR_OVERFLOW;
    memset(out, 0, len);
    for (size_t i = 0U; i < len; ++i) {
        const uint32_t limb = value->limbs[i / 4U];
        const uint32_t shift = (uint32_t)((i % 4U) * 8U);
        out[len - 1U - i] = (uint8_t)((limb >> shift) & 0xffU);
    }
    return HRT_CRYPTO_OK;
}

#ifdef __cplusplus
}
#endif

#endif
