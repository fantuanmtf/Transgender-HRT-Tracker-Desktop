#ifndef HRT_CRYPTO_RNG_OS_H
#define HRT_CRYPTO_RNG_OS_H

#include <stddef.h>
#include <stdint.h>

#include "hrt/crypto/status.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/random.h>
#include <unistd.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

static inline hrt_status hrt_rng_bytes(uint8_t* out, size_t len) {
    if (len == 0) return HRT_CRYPTO_OK;
    if (out == NULL) return HRT_CRYPTO_ERR_INVALID;

#ifdef _WIN32
    while (len > 0) {
        ULONG chunk = len > 0x7fffffffUL ? 0x7fffffffUL : (ULONG)len;
        NTSTATUS status = BCryptGenRandom(NULL, out, chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        if (status < 0) return HRT_CRYPTO_ERR_RNG;
        out += chunk;
        len -= (size_t)chunk;
    }
    return HRT_CRYPTO_OK;
#else
    size_t done = 0;
    while (done < len) {
        ssize_t n = getrandom(out + done, len - done, 0);
        if (n > 0) {
            done += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == ENOSYS || errno == EPERM)) {
            int fd = open("/dev/urandom", O_RDONLY);
            if (fd < 0) return HRT_CRYPTO_ERR_RNG;
        (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
            while (done < len) {
                ssize_t got = read(fd, out + done, len - done);
                if (got > 0) {
                    done += (size_t)got;
                } else if (got < 0 && errno == EINTR) {
                    continue;
                } else {
                    (void)close(fd);
                    return HRT_CRYPTO_ERR_RNG;
                }
            }
            (void)close(fd);
            return HRT_CRYPTO_OK;
        }
        return HRT_CRYPTO_ERR_RNG;
    }
    return HRT_CRYPTO_OK;
#endif
}

#ifdef __cplusplus
}
#endif

#endif
