#ifndef HRT_CRYPTO_BIGINT_MODEXP_H
#define HRT_CRYPTO_BIGINT_MODEXP_H

#include "hrt/crypto/bigint_add_sub.h"
#include "hrt/crypto/bigint_divmod.h"
#include "hrt/crypto/bigint_limbs.h"
#include "hrt/crypto/bigint_mul.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline hrt_status hrt_bigint_detail_add_mod(hrt_bigint* out,
                                                   const hrt_bigint* a,
                                                   const hrt_bigint* b,
                                                   const hrt_bigint* mod) {
    if (out == NULL || a == NULL || b == NULL || mod == NULL) return HRT_CRYPTO_ERR_INVALID;
    uint32_t sum[HRT_BIGINT_LIMBS + 1U] = {0};
    uint64_t carry = 0U;
    for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) {
        const uint64_t s = (uint64_t)a->limbs[i] + (uint64_t)b->limbs[i] + carry;
        sum[i] = (uint32_t)s;
        carry = s >> 32U;
    }
    sum[HRT_BIGINT_LIMBS] = (uint32_t)carry;
    int ge = sum[HRT_BIGINT_LIMBS] != 0U;
    if (ge == 0) {
        ge = 1;
        for (size_t i = HRT_BIGINT_LIMBS; i > 0U; --i) {
            if (sum[i - 1U] > mod->limbs[i - 1U]) {
                ge = 1;
                break;
            }
            if (sum[i - 1U] < mod->limbs[i - 1U]) {
                ge = 0;
                break;
            }
        }
    }
    if (ge != 0) {
        uint64_t borrow = 0U;
        for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) {
            const uint64_t sub = (uint64_t)mod->limbs[i] + borrow;
            const uint64_t sv = (uint64_t)sum[i];
            sum[i] = (uint32_t)(sv - sub);
            borrow = sv < sub ? 1U : 0U;
        }
        const uint64_t high = (uint64_t)sum[HRT_BIGINT_LIMBS];
        sum[HRT_BIGINT_LIMBS] = (uint32_t)(high - borrow);
    }
    if (sum[HRT_BIGINT_LIMBS] != 0U) return HRT_CRYPTO_ERR_OVERFLOW;
    memset(out, 0, sizeof *out);
    for (size_t i = 0U; i < HRT_BIGINT_LIMBS; ++i) out->limbs[i] = sum[i];
    return HRT_CRYPTO_OK;
}

static inline uint32_t hrt_bigint_detail_n0inv(uint32_t n0) {
    uint32_t inv = 1U;
    for (int i = 0; i < 5; ++i) inv *= 2U - n0 * inv;
    return (uint32_t)(0U - inv);
}

// Montgomery multiply for odd modulus with k active limbs: out = a*b*R^-1 mod n.
static inline hrt_status hrt_bigint_detail_mont_mul(hrt_bigint* out,
                                                    const hrt_bigint* a,
                                                    const hrt_bigint* b,
                                                    const hrt_bigint* mod,
                                                    size_t k,
                                                    uint32_t n0inv) {
    if (out == NULL || a == NULL || b == NULL || mod == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (k == 0U || k > HRT_BIGINT_LIMBS) return HRT_CRYPTO_ERR_INVALID;
    uint32_t t[HRT_BIGINT_WIDE_LIMBS + 2U] = {0};
    for (size_t i = 0U; i < k; ++i) {
        uint64_t carry = 0U;
        for (size_t j = 0U; j < k; ++j) {
            const uint64_t cur = (uint64_t)t[i + j] +
                                 (uint64_t)a->limbs[j] * (uint64_t)b->limbs[i] + carry;
            t[i + j] = (uint32_t)cur;
            carry = cur >> 32U;
        }
        size_t pos = i + k;
        while (carry != 0U && pos < HRT_BIGINT_WIDE_LIMBS + 2U) {
            const uint64_t cur = (uint64_t)t[pos] + carry;
            t[pos] = (uint32_t)cur;
            carry = cur >> 32U;
            ++pos;
        }
        if (carry != 0U) return HRT_CRYPTO_ERR_OVERFLOW;
    }
    for (size_t i = 0U; i < k; ++i) {
        const uint32_t m = t[i] * n0inv;
        uint64_t carry = 0U;
        for (size_t j = 0U; j < k; ++j) {
            const uint64_t cur = (uint64_t)t[i + j] +
                                 (uint64_t)m * (uint64_t)mod->limbs[j] + carry;
            t[i + j] = (uint32_t)cur;
            carry = cur >> 32U;
        }
        size_t pos = i + k;
        while (carry != 0U && pos < HRT_BIGINT_WIDE_LIMBS + 2U) {
            const uint64_t cur = (uint64_t)t[pos] + carry;
            t[pos] = (uint32_t)cur;
            carry = cur >> 32U;
            ++pos;
        }
        if (carry != 0U) return HRT_CRYPTO_ERR_OVERFLOW;
    }
    uint32_t res[HRT_BIGINT_LIMBS + 1U] = {0};
    for (size_t i = 0U; i < k; ++i) res[i] = t[k + i];
    res[k] = t[2U * k];
    int ge = res[k] != 0U;
    if (ge == 0) {
        ge = 1;
        for (size_t i = k; i > 0U; --i) {
            const uint32_t rv = res[i - 1U];
            const uint32_t mv = mod->limbs[i - 1U];
            if (rv > mv) {
                ge = 1;
                break;
            }
            if (rv < mv) {
                ge = 0;
                break;
            }
        }
    }
    if (ge != 0) {
        uint64_t borrow = 0U;
        for (size_t i = 0U; i < k; ++i) {
            const uint64_t sub = (uint64_t)mod->limbs[i] + borrow;
            const uint64_t rv = (uint64_t)res[i];
            res[i] = (uint32_t)(rv - sub);
            borrow = rv < sub ? 1U : 0U;
        }
        const uint64_t high = (uint64_t)res[k];
        res[k] = (uint32_t)(high - borrow);
    }
    if (res[k] != 0U) return HRT_CRYPTO_ERR_INTERNAL;
    memset(out, 0, sizeof *out);
    for (size_t i = 0U; i < k; ++i) out->limbs[i] = res[i];
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_bigint_detail_mont_rr(hrt_bigint* rr,
                                                   const hrt_bigint* mod,
                                                   size_t k) {
    if (rr == NULL || mod == NULL) return HRT_CRYPTO_ERR_INVALID;
    hrt_bigint r;
    memset(&r, 0, sizeof r);
    r.limbs[0] = 1U;
    const size_t iterations = 2U * 32U * k;
    for (size_t i = 0U; i < iterations; ++i) {
        const hrt_status status = hrt_bigint_detail_add_mod(&r, &r, &r, mod);
        if (status != HRT_CRYPTO_OK) return status;
    }
    *rr = r;
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_bigint_mul_mod(hrt_bigint* out,
                                            const hrt_bigint* a,
                                            const hrt_bigint* b,
                                            const hrt_bigint* mod) {
    if (out == NULL || a == NULL || b == NULL || mod == NULL) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_is_zero(mod)) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_is_one(mod)) {
        hrt_bigint_zero(out);
        return HRT_CRYPTO_OK;
    }
    hrt_bigint am;
    memset(&am, 0, sizeof am);
    hrt_bigint bm;
    memset(&bm, 0, sizeof bm);
    hrt_status status = hrt_bigint_mod(&am, a, mod);
    if (status != HRT_CRYPTO_OK) return status;
    status = hrt_bigint_mod(&bm, b, mod);
    if (status != HRT_CRYPTO_OK) return status;
    if ((mod->limbs[0] & 1U) == 0U) {
        hrt_bigint accum;
        memset(&accum, 0, sizeof accum);
        const size_t bits = hrt_bigint_bit_len(&bm);
        for (size_t bit = bits; bit > 0U; --bit) {
            status = hrt_bigint_detail_add_mod(&accum, &accum, &accum, mod);
            if (status != HRT_CRYPTO_OK) return status;
            const size_t index = bit - 1U;
            if (((bm.limbs[index / 32U] >> (index % 32U)) & 1U) != 0U) {
                status = hrt_bigint_detail_add_mod(&accum, &accum, &am, mod);
                if (status != HRT_CRYPTO_OK) return status;
            }
        }
        *out = accum;
        return HRT_CRYPTO_OK;
    }
    const size_t k = hrt_bigint_limb_len(mod);
    const uint32_t n0inv = hrt_bigint_detail_n0inv(mod->limbs[0]);
    hrt_bigint rr;
    memset(&rr, 0, sizeof rr);
    status = hrt_bigint_detail_mont_rr(&rr, mod, k);
    if (status != HRT_CRYPTO_OK) return status;
    hrt_bigint a_m;
    memset(&a_m, 0, sizeof a_m);
    hrt_bigint b_m;
    memset(&b_m, 0, sizeof b_m);
    status = hrt_bigint_detail_mont_mul(&a_m, &am, &rr, mod, k, n0inv);
    if (status != HRT_CRYPTO_OK) return status;
    status = hrt_bigint_detail_mont_mul(&b_m, &bm, &rr, mod, k, n0inv);
    if (status != HRT_CRYPTO_OK) return status;
    hrt_bigint product;
    memset(&product, 0, sizeof product);
    status = hrt_bigint_detail_mont_mul(&product, &a_m, &b_m, mod, k, n0inv);
    if (status != HRT_CRYPTO_OK) return status;
    hrt_bigint one;
    memset(&one, 0, sizeof one);
    one.limbs[0] = 1U;
    return hrt_bigint_detail_mont_mul(out, &product, &one, mod, k, n0inv);
}

static inline hrt_status hrt_bigint_modexp(hrt_bigint* out,
                                           const hrt_bigint* base,
                                           const hrt_bigint* exponent,
                                           const hrt_bigint* modulus) {
    if (out == NULL || base == NULL || exponent == NULL || modulus == NULL) {
        return HRT_CRYPTO_ERR_INVALID;
    }
    if (hrt_bigint_is_zero(modulus)) return HRT_CRYPTO_ERR_INVALID;
    if (hrt_bigint_is_one(modulus)) {
        hrt_bigint_zero(out);
        return HRT_CRYPTO_OK;
    }
    hrt_bigint base_mod;
    memset(&base_mod, 0, sizeof base_mod);
    hrt_status status = hrt_bigint_mod(&base_mod, base, modulus);
    if (status != HRT_CRYPTO_OK) return status;
    const size_t bits = hrt_bigint_bit_len(exponent);
    if ((modulus->limbs[0] & 1U) == 0U) {
        hrt_bigint result;
        memset(&result, 0, sizeof result);
        result.limbs[0] = 1U;
        for (size_t bit = bits; bit > 0U; --bit) {
            status = hrt_bigint_mul_mod(&result, &result, &result, modulus);
            if (status != HRT_CRYPTO_OK) return status;
            const size_t index = bit - 1U;
            if (((exponent->limbs[index / 32U] >> (index % 32U)) & 1U) != 0U) {
                status = hrt_bigint_mul_mod(&result, &result, &base_mod, modulus);
                if (status != HRT_CRYPTO_OK) return status;
            }
        }
        *out = result;
        return HRT_CRYPTO_OK;
    }
    const size_t k = hrt_bigint_limb_len(modulus);
    const uint32_t n0inv = hrt_bigint_detail_n0inv(modulus->limbs[0]);
    hrt_bigint rr;
    memset(&rr, 0, sizeof rr);
    status = hrt_bigint_detail_mont_rr(&rr, modulus, k);
    if (status != HRT_CRYPTO_OK) return status;
    hrt_bigint one;
    memset(&one, 0, sizeof one);
    one.limbs[0] = 1U;
    hrt_bigint result_m;
    memset(&result_m, 0, sizeof result_m);
    hrt_bigint base_m;
    memset(&base_m, 0, sizeof base_m);
    status = hrt_bigint_detail_mont_mul(&result_m, &one, &rr, modulus, k, n0inv);
    if (status != HRT_CRYPTO_OK) return status;
    status = hrt_bigint_detail_mont_mul(&base_m, &base_mod, &rr, modulus, k, n0inv);
    if (status != HRT_CRYPTO_OK) return status;
    for (size_t bit = bits; bit > 0U; --bit) {
        hrt_bigint next;
        memset(&next, 0, sizeof next);
        status = hrt_bigint_detail_mont_mul(&next, &result_m, &result_m, modulus, k, n0inv);
        if (status != HRT_CRYPTO_OK) return status;
        result_m = next;
        const size_t index = bit - 1U;
        if (((exponent->limbs[index / 32U] >> (index % 32U)) & 1U) != 0U) {
            status = hrt_bigint_detail_mont_mul(&next, &result_m, &base_m, modulus, k, n0inv);
            if (status != HRT_CRYPTO_OK) return status;
            result_m = next;
        }
    }
    return hrt_bigint_detail_mont_mul(out, &result_m, &one, modulus, k, n0inv);
}

#ifdef __cplusplus
}
#endif

#endif
