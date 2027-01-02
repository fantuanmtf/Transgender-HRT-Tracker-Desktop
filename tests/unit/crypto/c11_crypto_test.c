#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/sha256.h"
#include "hrt/crypto/sha512.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"

int hrt_c11_crypto_smoke(unsigned char out_hash[32]) {
    static const unsigned char input[3] = {'a', 'b', 'c'};
    if (hrt_sha256(out_hash, input, sizeof input) != HRT_CRYPTO_OK) {
        return 1;
    }
    unsigned char random_bytes[8];
    if (hrt_rng_bytes(random_bytes, sizeof random_bytes) != HRT_CRYPTO_OK) {
        return 2;
    }
    hrt_secure_zero(random_bytes, sizeof random_bytes);
    for (size_t i = 0; i < sizeof random_bytes; ++i) {
        if (random_bytes[i] != 0) return 3;
    }
    unsigned char digest[64];
    if (hrt_sha512(digest, input, sizeof input) != HRT_CRYPTO_OK) {
        return 4;
    }
    hrt_secure_zero(digest, sizeof digest);
    return hrt_ct_equal(input, input, sizeof input) == 1 ? 0 : 5;
}
