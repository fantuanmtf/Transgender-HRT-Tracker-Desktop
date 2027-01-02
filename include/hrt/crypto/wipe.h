#ifndef HRT_CRYPTO_WIPE_H
#define HRT_CRYPTO_WIPE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline void hrt_secure_zero(void* ptr, size_t len) {
    if (ptr == NULL || len == 0) return;
    volatile unsigned char* p = (volatile unsigned char*)ptr;
    while (len > 0) {
        *p++ = 0;
        --len;
    }
}

static inline int hrt_ct_equal(const uint8_t* a, const uint8_t* b, size_t len) {
    if (len == 0) return 1;
    if (a == NULL || b == NULL) return 0;
    uint8_t diff = 0;
    for (size_t i = 0; i < len; ++i) {
        diff = (uint8_t)(diff | (uint8_t)(a[i] ^ b[i]));
    }
    return diff == 0 ? 1 : 0;
}

#ifdef __cplusplus
}
#endif

#endif
