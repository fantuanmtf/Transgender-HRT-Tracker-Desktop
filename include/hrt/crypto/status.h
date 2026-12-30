#ifndef HRT_CRYPTO_STATUS_H
#define HRT_CRYPTO_STATUS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum hrt_status {
    HRT_CRYPTO_OK = 0,
    HRT_CRYPTO_ERR_INVALID = 1,
    HRT_CRYPTO_ERR_RNG = 2,
    HRT_CRYPTO_ERR_OVERFLOW = 3,
    HRT_CRYPTO_ERR_AUTH = 4,
    HRT_CRYPTO_ERR_INTERNAL = 5
} hrt_status;

#ifdef __cplusplus
}
#endif

#endif
