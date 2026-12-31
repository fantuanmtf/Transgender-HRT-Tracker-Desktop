#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hrt/app/external_backend.h"
#include "hrt/base/result.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/wipe.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace hrt {

namespace openssl_detail {


inline void wipe_string(std::string& value) {
    if (!value.empty()) hrt_secure_zero(value.data(), value.size());
    value.clear();
}

inline std::string path_string(const std::filesystem::path& path) {
    return path.string();
}

inline bool write_private_file(const std::filesystem::path& path, std::string_view data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out) return false;
#ifndef _WIN32
    (void)::chmod(path.c_str(), 0600);
#endif
    return true;
}

inline Result<std::string> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Result<std::string>::err(ErrorCode::io_error, "cannot read temporary file");
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) return Result<std::string>::err(ErrorCode::io_error, "cannot read temporary file");
    return Result<std::string>::ok(std::move(data));
}

struct TempDir {
    std::filesystem::path path;
    TempDir() = default;
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&& other) noexcept : path(std::move(other.path)) { other.path.clear(); }
    TempDir& operator=(TempDir&& other) noexcept {
        if (this != &other) {
            cleanup();
            path = std::move(other.path);
            other.path.clear();
        }
        return *this;
    }
    ~TempDir() { cleanup(); }
    void cleanup() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
            path.clear();
        }
    }
};

inline Result<TempDir> make_temp_dir() {
    std::error_code ec;
    const auto base = std::filesystem::temp_directory_path(ec);
    if (ec) return Result<TempDir>::err(ErrorCode::io_error, "cannot locate temporary directory");
    for (int attempt = 0; attempt < 50; ++attempt) {
        std::uint8_t random[8] = {};
        if (hrt_rng_bytes(random, sizeof random) != HRT_CRYPTO_OK) {
            return Result<TempDir>::err(ErrorCode::internal, "random generator failed");
        }
        static constexpr char kHex[] = "0123456789abcdef";
        std::string suffix;
        for (std::uint8_t b : random) {
            suffix.push_back(kHex[b >> 4]);
            suffix.push_back(kHex[b & 0x0fU]);
        }
        const auto candidate = base / ("hrt-openssl-" + suffix);
        if (std::filesystem::create_directory(candidate, ec)) {
#ifndef _WIN32
            (void)::chmod(candidate.c_str(), 0700);
#endif
            TempDir result;
            result.path = candidate;
            return Result<TempDir>::ok(std::move(result));
        }
        if (ec) return Result<TempDir>::err(ErrorCode::io_error, "cannot create private temp directory");
    }
    return Result<TempDir>::err(ErrorCode::io_error, "cannot create private temp directory");
}

inline Result<void> encrypt_cms(const std::string& cert_pem, std::string_view plaintext,
                                std::string& ciphertext, const std::string& program) {
    std::error_code ec;
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<void>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto cert = temp.path / "cert.pem";
    const auto plain = temp.path / "plain.json";
    const auto cipher = temp.path / "cipher.der";
    if (!write_private_file(cert, cert_pem) || !write_private_file(plain, plaintext)) {
        return Result<void>::err(ErrorCode::io_error, "cannot write OpenSSL temporary input");
    }
    const auto run = run_process(program,
                                 {"cms", "-encrypt", "-aes-256-gcm", "-binary", "-outform", "DER",
                                  "-in", path_string(plain), "-out", path_string(cipher),
                                  path_string(cert)},
                                 {});
    if (!run.ok()) return Result<void>::err(run.error().code, run.error().message);
    if (run.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported,
                                 "OpenSSL CMS AES-256-GCM encryption failed");
    }
    const auto data = read_file(cipher);
    if (!data.ok()) return Result<void>::err(data.error().code, data.error().message);
    ciphertext = data.value();
    return Result<void>::success();
}

inline Result<std::string> decrypt_cms(const std::string& key_pem, std::string_view ciphertext,
                                       std::string_view password, const std::string& program) {
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<std::string>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto key = temp.path / "key.pem";
    const auto cipher = temp.path / "cipher.der";
    const auto plain = temp.path / "plain.json";
    if (!write_private_file(key, key_pem) || !write_private_file(cipher, ciphertext)) {
        return Result<std::string>::err(ErrorCode::io_error, "cannot write OpenSSL temporary input");
    }
    std::string stdin_text(password);
    stdin_text.push_back('\n');
    const auto run = run_process(program,
                                 {"cms", "-decrypt", "-inform", "DER", "-in", path_string(cipher),
                                  "-inkey", path_string(key), "-passin", "stdin", "-out",
                                  path_string(plain)},
                                 stdin_text);
    wipe_string(stdin_text);
    if (!run.ok()) return Result<std::string>::err(run.error().code, run.error().message);
    if (run.value().exit_code != 0) {
        return Result<std::string>::err(ErrorCode::corrupt_data, "OpenSSL CMS decryption failed");
    }
    return read_file(plain);
}

}  // namespace openssl_detail

}  // namespace hrt
