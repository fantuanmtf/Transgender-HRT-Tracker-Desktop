#include "hrt/crypto/aes_gcm.h"
#include "hrt/crypto/bigint_add_sub.h"
#include "hrt/crypto/bigint_divmod.h"
#include "hrt/crypto/bigint_limbs.h"
#include "hrt/crypto/bigint_modexp.h"
#include "hrt/crypto/bigint_mul.h"
#include "hrt/crypto/endian.h"
#include "hrt/crypto/hmac.h"
#include "hrt/crypto/pbkdf2.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/rsa_key.h"
#include "hrt/crypto/rsa_keygen.h"
#include "hrt/crypto/rsa_oaep.h"
#include "hrt/crypto/sha256.h"
#include "hrt/crypto/sha512.h"
#include "hrt/crypto/status.h"
#include "hrt/crypto/wipe.h"

int hrt_c11_all_headers_smoke(void) {
    hrt_bigint a = {0};
    hrt_bigint b = {0};
    hrt_bigint out = {0};
    a.limbs[0] = 1;
    b.limbs[0] = 1;
    return hrt_bigint_add(&out, &a, &b) == HRT_CRYPTO_OK && out.limbs[0] == 2 ? 0 : 1;
}
