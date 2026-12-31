#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hrt/crypto/bigint_add_sub.h"
#include "hrt/crypto/bigint_divmod.h"
#include "hrt/crypto/bigint_limbs.h"
#include "hrt/crypto/bigint_modexp.h"
#include "hrt/crypto/bigint_mul.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/rsa_key.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline uint32_t hrt_rsa_detail_mod_small(const hrt_bigint* value, uint32_t divisor) {
    uint64_t remainder = 0;
    for (size_t i = HRT_BIGINT_LIMBS; i > 0; --i) {
        remainder = ((remainder << 32) | value->limbs[i - 1]) % divisor;
    }
    return (uint32_t)remainder;
}

static inline uint32_t hrt_rsa_detail_div_small(hrt_bigint* quotient, const hrt_bigint* value,
                                                 uint32_t divisor) {
    uint64_t remainder = 0;
    for (size_t i = HRT_BIGINT_LIMBS; i > 0; --i) {
        const uint64_t current = (remainder << 32) | value->limbs[i - 1];
        quotient->limbs[i - 1] = (uint32_t)(current / divisor);
        remainder = current % divisor;
    }
    return (uint32_t)remainder;
}

static inline void hrt_rsa_detail_rshift1(hrt_bigint* value) {
    uint32_t carry = 0;
    for (size_t i = HRT_BIGINT_LIMBS; i > 0; --i) {
        const uint32_t next_carry = value->limbs[i - 1] & 1U;
        value->limbs[i - 1] = (value->limbs[i - 1] >> 1) | (carry << 31);
        carry = next_carry;
    }
}

static inline int hrt_rsa_detail_is_probable_prime(const hrt_bigint* n) {
    hrt_bigint one;
    memset(&one, 0, sizeof one);
    hrt_bigint two;
    memset(&two, 0, sizeof two);
    hrt_bigint_set_u32(&one, 1);
    hrt_bigint_set_u32(&two, 2);
    if ((n->limbs[0] & 1U) == 0 || hrt_bigint_compare(n, &two) < 0) return 0;

    hrt_bigint n_minus_one;

    memset(&n_minus_one, 0, sizeof n_minus_one);
    uint32_t borrow = 0;
    if (hrt_bigint_sub(&n_minus_one, n, &one, &borrow) != HRT_CRYPTO_OK || borrow != 0) return 0;
    hrt_bigint d = n_minus_one;
    uint32_t s = 0;
    while ((d.limbs[0] & 1U) == 0) {
        hrt_rsa_detail_rshift1(&d);
        ++s;
        if (s > HRT_BIGINT_LIMBS * 32U) return 0;
    }

    static const uint32_t bases[] = {2, 3, 5, 7, 11, 13, 17, 19};
    for (size_t b = 0; b < sizeof bases / sizeof bases[0]; ++b) {
        hrt_bigint base;
        memset(&base, 0, sizeof base);
        hrt_bigint x;
        memset(&x, 0, sizeof x);
        hrt_bigint_set_u32(&base, bases[b]);
        if (hrt_bigint_modexp(&x, &base, &d, n) != HRT_CRYPTO_OK) return 0;
        if (hrt_bigint_is_one(&x)) continue;
        if (hrt_bigint_compare(&x, &n_minus_one) == 0) continue;
        int passed = 0;
        for (uint32_t r = 1; r < s; ++r) {
            hrt_bigint squared;
            memset(&squared, 0, sizeof squared);
            if (hrt_bigint_mul_mod(&squared, &x, &x, n) != HRT_CRYPTO_OK) return 0;
            x = squared;
            if (hrt_bigint_compare(&x, &n_minus_one) == 0) {
                passed = 1;
                break;
            }
            if (hrt_bigint_is_one(&x)) return 0;
        }
        if (!passed) return 0;
    }
    return 1;
}

/* Small primes up to 997 for trial division before Miller-Rabin. */
static const uint16_t hrt_rsa_detail_small_primes[] = {
    3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67,
    71, 73, 79, 83, 89, 97, 101, 103, 107, 109, 113, 127, 131, 137, 139,
    149, 151, 157, 163, 167, 173, 179, 181, 191, 193, 197, 199, 211, 223,
    227, 229, 233, 239, 241, 251, 257, 263, 269, 271, 277, 281, 283, 293,
    307, 311, 313, 317, 331, 337, 347, 349, 353, 359, 367, 373, 379, 383,
    389, 397, 401, 409, 419, 421, 431, 433, 439, 443, 449, 457, 461, 463,
    467, 479, 487, 491, 499, 503, 509, 521, 523, 541, 547, 557, 563, 569,
    571, 577, 587, 593, 599, 601, 607, 613, 617, 619, 631, 641, 643, 647,
    653, 659, 661, 673, 677, 683, 691, 701, 709, 719, 727, 733, 739, 743,
    751, 757, 761, 769, 773, 787, 797, 809, 811, 821, 823, 827, 829, 839,
    853, 857, 859, 863, 877, 881, 883, 887, 907, 911, 919, 929, 937, 941,
    947, 953, 967, 971, 977, 983, 991, 997,
};

static inline hrt_status hrt_rsa_detail_random_prime(uint8_t out[HRT_RSA_PRIME_BYTES]) {
    for (int attempt = 0; attempt < 20000; ++attempt) {
        uint8_t bytes[HRT_RSA_PRIME_BYTES] = {0};
        hrt_status status = hrt_rng_bytes(bytes, sizeof bytes);
        if (status != HRT_CRYPTO_OK) return status;
        bytes[0] = (uint8_t)(bytes[0] | 0xc0U);
        bytes[HRT_RSA_PRIME_BYTES - 1] = (uint8_t)(bytes[HRT_RSA_PRIME_BYTES - 1] | 1U);
        hrt_bigint candidate;
        memset(&candidate, 0, sizeof candidate);
        if (hrt_bigint_from_be(&candidate, bytes, sizeof bytes) != HRT_CRYPTO_OK) {
            return HRT_CRYPTO_ERR_INTERNAL;
        }
        int divisible = 0;
        for (size_t i = 0; i < sizeof hrt_rsa_detail_small_primes / sizeof hrt_rsa_detail_small_primes[0]; ++i) {
            if (hrt_rsa_detail_mod_small(&candidate, hrt_rsa_detail_small_primes[i]) == 0) {
                divisible = 1;
                break;
            }
        }
        if (divisible) continue;
        if (hrt_rsa_detail_mod_small(&candidate, HRT_RSA_PUBLIC_EXPONENT) == 1) continue;
        if (!hrt_rsa_detail_is_probable_prime(&candidate)) continue;
        return hrt_bigint_to_be(&candidate, out, HRT_RSA_PRIME_BYTES);
    }
    return HRT_CRYPTO_ERR_INTERNAL;
}

static inline int hrt_rsa_detail_ext_gcd(int64_t a, int64_t b, int64_t* x, int64_t* y) {
    int64_t old_r = a;
    int64_t r = b;
    int64_t old_s = 1;
    int64_t s = 0;
    int64_t old_t = 0;
    int64_t t = 1;
    while (r != 0) {
        const int64_t q = old_r / r;
        const int64_t next_r = old_r - q * r;
        old_r = r;
        r = next_r;
        const int64_t next_s = old_s - q * s;
        old_s = s;
        s = next_s;
        const int64_t next_t = old_t - q * t;
        old_t = t;
        t = next_t;
    }
    *x = old_s;
    *y = old_t;
    return old_r == 1;
}

static inline void hrt_rsa_detail_sub_small(hrt_bigint* value, uint32_t amount) {
    uint64_t borrow = amount;
    for (size_t i = 0; i < HRT_BIGINT_LIMBS && borrow != 0; ++i) {
        const uint64_t current = value->limbs[i];
        if (current >= borrow) {
            value->limbs[i] = (uint32_t)(current - borrow);
            borrow = 0;
        } else {
            value->limbs[i] = (uint32_t)(((uint64_t)1 << 32) + current - borrow);
            borrow = 1;
        }
    }
}

static inline int hrt_rsa_detail_ge_small(const hrt_bigint* value, uint32_t amount) {
    for (size_t i = 1; i < HRT_BIGINT_LIMBS; ++i) {
        if (value->limbs[i] != 0) return 1;
    }
    return value->limbs[0] >= amount;
}

static inline hrt_status hrt_rsa_detail_add_signed_small(hrt_bigint* out, const hrt_bigint* base,
                                                        int64_t delta, const hrt_bigint* mod) {
    if (delta >= 0) {
        uint32_t temp[HRT_BIGINT_LIMBS + 1];
        memcpy(temp, base->limbs, sizeof base->limbs);
        temp[HRT_BIGINT_LIMBS] = 0;
        uint64_t carry = (uint64_t)delta;
        for (size_t i = 0; i <= HRT_BIGINT_LIMBS && carry != 0; ++i) {
            const uint64_t current = (uint64_t)temp[i] + carry;
            temp[i] = (uint32_t)current;
            carry = current >> 32;
        }
        if (carry != 0) return HRT_CRYPTO_ERR_OVERFLOW;
        int cmp = 0;
        if (temp[HRT_BIGINT_LIMBS] != 0) {
            cmp = 1;
        } else {
            for (size_t i = HRT_BIGINT_LIMBS; i > 0; --i) {
                if (temp[i - 1] != mod->limbs[i - 1]) {
                    cmp = temp[i - 1] > mod->limbs[i - 1] ? 1 : -1;
                    break;
                }
            }
        }
        if (cmp >= 0) {
            uint64_t borrow = 0;
            for (size_t i = 0; i <= HRT_BIGINT_LIMBS; ++i) {
                const uint64_t sub = (i < HRT_BIGINT_LIMBS ? mod->limbs[i] : 0U) + borrow;
                const uint64_t current = temp[i];
                if (current >= sub) {
                    temp[i] = (uint32_t)(current - sub);
                    borrow = 0;
                } else {
                    temp[i] = (uint32_t)(((uint64_t)1 << 32) + current - sub);
                    borrow = 1;
                }
            }
            if (borrow != 0 || temp[HRT_BIGINT_LIMBS] != 0) return HRT_CRYPTO_ERR_INTERNAL;
        }
        memcpy(out->limbs, temp, sizeof out->limbs);
        return HRT_CRYPTO_OK;
    }

    const uint32_t amount = (uint32_t)(-delta);
    if (hrt_rsa_detail_ge_small(base, amount)) {
        *out = *base;
        hrt_rsa_detail_sub_small(out, amount);
        return HRT_CRYPTO_OK;
    }
    const uint32_t difference = amount - base->limbs[0];
    *out = *mod;
    hrt_rsa_detail_sub_small(out, difference);
    return HRT_CRYPTO_OK;
}

static inline hrt_status hrt_rsa_generate(hrt_rsa_private_key* priv) {
    if (priv == NULL) return HRT_CRYPTO_ERR_INVALID;
    hrt_rsa_private_key result;
    memset(&result, 0, sizeof result);
    result.e = HRT_RSA_PUBLIC_EXPONENT;
    hrt_bigint one;
    memset(&one, 0, sizeof one);
    hrt_bigint_set_u32(&one, 1);
    hrt_bigint e_big;
    memset(&e_big, 0, sizeof e_big);
    hrt_bigint_set_u32(&e_big, result.e);

    for (int attempt = 0; attempt < 8; ++attempt) {
        uint8_t p_bytes[HRT_RSA_PRIME_BYTES] = {0};
        uint8_t q_bytes[HRT_RSA_PRIME_BYTES] = {0};
        hrt_status status = hrt_rsa_detail_random_prime(p_bytes);
        if (status != HRT_CRYPTO_OK) return status;
        int distinct = 0;
        for (int q_try = 0; q_try < 8 && !distinct; ++q_try) {
            status = hrt_rsa_detail_random_prime(q_bytes);
            if (status != HRT_CRYPTO_OK) return status;
            distinct = memcmp(p_bytes, q_bytes, HRT_RSA_PRIME_BYTES) != 0;
        }
        if (!distinct) continue;

        hrt_bigint p;

        memset(&p, 0, sizeof p);
        hrt_bigint q;
        memset(&q, 0, sizeof q);
        hrt_bigint p_minus_one;
        memset(&p_minus_one, 0, sizeof p_minus_one);
        hrt_bigint q_minus_one;
        memset(&q_minus_one, 0, sizeof q_minus_one);
        hrt_bigint_wide product;
        memset(&product, 0, sizeof product);
        hrt_bigint n;
        memset(&n, 0, sizeof n);
        if (hrt_bigint_from_be(&p, p_bytes, sizeof p_bytes) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        if (hrt_bigint_from_be(&q, q_bytes, sizeof q_bytes) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        uint32_t borrow = 0;
        if (hrt_bigint_sub(&p_minus_one, &p, &one, &borrow) != HRT_CRYPTO_OK || borrow != 0) {
            return HRT_CRYPTO_ERR_INTERNAL;
        }
        if (hrt_bigint_sub(&q_minus_one, &q, &one, &borrow) != HRT_CRYPTO_OK || borrow != 0) {
            return HRT_CRYPTO_ERR_INTERNAL;
        }
        if (hrt_bigint_mul_wide(&product, &p, &q) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        for (size_t i = HRT_BIGINT_LIMBS; i < HRT_BIGINT_WIDE_LIMBS; ++i) {
            if (product.limbs[i] != 0) return HRT_CRYPTO_ERR_INTERNAL;
        }
        memcpy(n.limbs, product.limbs, sizeof n.limbs);
        if ((n.limbs[HRT_BIGINT_LIMBS - 1] & 0x80000000U) == 0) continue;

        hrt_bigint_wide phi_wide;

        memset(&phi_wide, 0, sizeof phi_wide);
        hrt_bigint phi;
        memset(&phi, 0, sizeof phi);
        if (hrt_bigint_mul_wide(&phi_wide, &p_minus_one, &q_minus_one) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        for (size_t i = HRT_BIGINT_LIMBS; i < HRT_BIGINT_WIDE_LIMBS; ++i) {
            if (phi_wide.limbs[i] != 0) return HRT_CRYPTO_ERR_INTERNAL;
        }
        memcpy(phi.limbs, phi_wide.limbs, sizeof phi.limbs);
        hrt_bigint quotient;
        memset(&quotient, 0, sizeof quotient);
        const uint32_t remainder = hrt_rsa_detail_div_small(&quotient, &phi, result.e);
        if (remainder == 0) continue;
        int64_t x = 0;
        int64_t y = 0;
        if (!hrt_rsa_detail_ext_gcd((int64_t)result.e, (int64_t)remainder, &x, &y)) continue;
        const uint64_t abs_y = y < 0 ? (uint64_t)(-y) : (uint64_t)y;
        hrt_bigint y_big;
        memset(&y_big, 0, sizeof y_big);
        hrt_bigint_set_u32(&y_big, (uint32_t)abs_y);
        hrt_bigint term;
        memset(&term, 0, sizeof term);
        if (hrt_bigint_mul_mod(&term, &quotient, &y_big, &phi) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        hrt_bigint d;
        memset(&d, 0, sizeof d);
        if (y < 0) {
            if (hrt_rsa_detail_add_signed_small(&d, &term, x, &phi) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        } else {
            hrt_bigint neg_term;
            memset(&neg_term, 0, sizeof neg_term);
            uint32_t borrow = 0;
            if (hrt_bigint_sub(&neg_term, &phi, &term, &borrow) != HRT_CRYPTO_OK || borrow != 0) return HRT_CRYPTO_ERR_INTERNAL;
            if (hrt_rsa_detail_add_signed_small(&d, &neg_term, x, &phi) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        }
        if (hrt_bigint_is_zero(&d)) continue;

        if (hrt_bigint_to_be(&n, result.n, sizeof result.n) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        if (hrt_bigint_to_be(&d, result.d, sizeof result.d) != HRT_CRYPTO_OK) return HRT_CRYPTO_ERR_INTERNAL;
        memcpy(result.p, p_bytes, sizeof result.p);
        memcpy(result.q, q_bytes, sizeof result.q);
        if (hrt_rsa_validate_private(&result) != HRT_CRYPTO_OK) continue;
        *priv = result;
        hrt_secure_zero(&result, sizeof result);
        return HRT_CRYPTO_OK;
    }
    hrt_secure_zero(&result, sizeof result);
    return HRT_CRYPTO_ERR_INTERNAL;
}

#ifdef __cplusplus
}
#endif
