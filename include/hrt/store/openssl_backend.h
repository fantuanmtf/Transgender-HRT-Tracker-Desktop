#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hrt/app/external_backend.h"
#include "hrt/base/result.h"
#include "hrt/crypto/aes_gcm.h"
#include "hrt/crypto/endian.h"
#include "hrt/crypto/hmac.h"
#include "hrt/crypto/pbkdf2.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/wipe.h"
#include "hrt/store/own_slots.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace hrt {

enum class OpenSslOpenStatus { opened, duress, wrong_password, corrupt };

struct OpenSslMetadata {
    std::array<std::uint8_t, 32> salt{};
    std::uint32_t iterations{kOwnPbkdf2Iterations};
    std::array<OwnSlot, kOwnSlotCount> slots{};
    std::string cert_pem;
    std::string key_pem;
};

struct OpenSslOpenResult {
    OpenSslOpenStatus status{OpenSslOpenStatus::corrupt};
    Vault vault;
    bool has_metadata{false};
    OpenSslMetadata metadata;
};

namespace openssl_detail {

inline constexpr char kSlotKeyLabel[] = "HRTV1-SLOTKEY";
inline constexpr char kSlotAadLabel[] = "HRTV1-SLOT";
inline constexpr std::size_t kSlotKeyLabelBytes = 13;
inline constexpr std::size_t kSlotAadBytes = 10;
inline constexpr std::size_t kTokenBytes = 40;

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

inline hrt_status derive_slot_key(std::uint8_t out[32], const std::uint8_t base[32],
                                  std::uint8_t index) {
    std::uint8_t data[kSlotKeyLabelBytes + 1] = {};
    std::memcpy(data, kSlotKeyLabel, kSlotKeyLabelBytes);
    data[kSlotKeyLabelBytes] = index;
    return hrt_hmac_sha256(out, base, 32, data, sizeof data);
}

inline void make_slot_aad(std::uint8_t out[kSlotAadBytes + 1], std::uint8_t index) {
    std::memcpy(out, kSlotAadLabel, kSlotAadBytes);
    out[kSlotAadBytes] = index;
}

inline Result<void> make_slot(OwnSlot& slot, const std::uint8_t base[32], std::uint8_t index,
                              const std::array<std::uint8_t, kTokenBytes>& token) {
    std::uint8_t key[32] = {};
    std::uint8_t aad[kSlotAadBytes + 1] = {};
    if (derive_slot_key(key, base, index) != HRT_CRYPTO_OK ||
        hrt_rng_bytes(slot.nonce.data(), slot.nonce.size()) != HRT_CRYPTO_OK) {
        return Result<void>::err(ErrorCode::internal, "slot key preparation failed");
    }
    make_slot_aad(aad, index);
    const hrt_status status =
        hrt_aes256_gcm_encrypt(key, slot.nonce.data(), aad, sizeof aad, token.data(), token.size(),
                               slot.ciphertext.data(), slot.tag.data());
    hrt_secure_zero(key, sizeof key);
    if (status != HRT_CRYPTO_OK) {
        return Result<void>::err(ErrorCode::internal, "slot encryption failed");
    }
    return Result<void>::success();
}

inline bool is_all_zero(const std::uint8_t* data, std::size_t len) {
    std::uint8_t acc = 0;
    for (std::size_t i = 0; i < len; ++i) acc = static_cast<std::uint8_t>(acc | data[i]);
    return acc == 0;
}

}  // namespace openssl_detail

inline Result<void> probe_openssl_cms(const std::string& program = "openssl") {
    using namespace openssl_detail;
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<void>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto key = temp.path / "key.pem";
    const auto cert = temp.path / "cert.pem";
    const auto plain = temp.path / "plain";
    const auto cipher = temp.path / "cipher.der";
    const auto out = temp.path / "out";
    const std::string pass = "hrt-openssl-probe\n";
    if (!write_private_file(plain, "hrt-probe-payload")) {
        return Result<void>::err(ErrorCode::io_error, "cannot write OpenSSL probe input");
    }
    const auto gen = run_process(program,
                                 {"genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048",
                                  "-aes-256-cbc", "-pass", "stdin", "-out", path_string(key)},
                                 pass);
    if (!gen.ok()) return Result<void>::err(gen.error().code, gen.error().message);
    if (gen.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported, "OpenSSL key generation is unavailable");
    }
    const auto req = run_process(program,
                                 {"req", "-new", "-x509", "-key", path_string(key), "-passin",
                                  "stdin", "-subj", "/CN=hrt-probe", "-days", "1", "-out",
                                  path_string(cert)},
                                 pass);
    if (!req.ok()) return Result<void>::err(req.error().code, req.error().message);
    if (req.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported, "OpenSSL certificate creation is unavailable");
    }
    const auto enc = run_process(program,
                                 {"cms", "-encrypt", "-aes-256-gcm", "-binary", "-outform", "DER",
                                  "-in", path_string(plain), "-out", path_string(cipher),
                                  path_string(cert)},
                                 {});
    if (!enc.ok()) return Result<void>::err(enc.error().code, enc.error().message);
    if (enc.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported,
                                 "OpenSSL CMS AES-256-GCM encryption is unavailable");
    }
    const auto dec = run_process(program,
                                 {"cms", "-decrypt", "-inform", "DER", "-in", path_string(cipher),
                                  "-inkey", path_string(key), "-passin", "stdin", "-out",
                                  path_string(out)},
                                 pass);
    if (!dec.ok()) return Result<void>::err(dec.error().code, dec.error().message);
    if (dec.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported,
                                 "OpenSSL CMS AES-256-GCM decryption is unavailable");
    }
    const auto check = read_file(out);
    if (!check.ok() || check.value() != "hrt-probe-payload") {
        return Result<void>::err(ErrorCode::unsupported, "OpenSSL CMS AES-256-GCM probe mismatch");
    }
    return Result<void>::success();
}

inline Result<OpenSslMetadata> encode_openssl_metadata(const OpenSslMetadata& metadata) {
    if (metadata.cert_pem.empty() || metadata.key_pem.empty() ||
        metadata.cert_pem.size() > (1U << 20) || metadata.key_pem.size() > (1U << 20) ||
        metadata.iterations < kOwnPbkdf2Iterations || metadata.iterations > kOwnPbkdf2MaxIterations) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "invalid OpenSSL metadata");
    }
    return Result<OpenSslMetadata>::ok(metadata);
}

inline Result<std::string> seal_openssl_vault_with_metadata(
    const Vault& vault, const OpenSslMetadata& metadata, const std::string& program = "openssl") {
    using namespace openssl_detail;
    const auto checked = encode_openssl_metadata(metadata);
    if (!checked.ok()) return Result<std::string>::err(checked.error().code, checked.error().message);
    const auto encoded = encode_vault(vault);
    if (!encoded.ok()) return Result<std::string>::err(encoded.error().code, encoded.error().message);
    std::string cipher;
    const auto encrypted = encrypt_cms(metadata.cert_pem, encoded.value(), cipher, program);
    if (!encrypted.ok()) return Result<std::string>::err(encrypted.error().code, encrypted.error().message);
    std::vector<std::uint8_t> meta;
    const auto push_be32 = [&meta](std::uint32_t value) {
        std::uint8_t bytes[4] = {};
        hrt_store_be32(bytes, value);
        meta.insert(meta.end(), bytes, bytes + 4);
    };
    meta.insert(meta.end(), metadata.salt.begin(), metadata.salt.end());
    push_be32(metadata.iterations);
    for (const OwnSlot& slot : metadata.slots) {
        meta.insert(meta.end(), slot.nonce.begin(), slot.nonce.end());
        meta.insert(meta.end(), slot.ciphertext.begin(), slot.ciphertext.end());
        meta.insert(meta.end(), slot.tag.begin(), slot.tag.end());
    }
    push_be32(static_cast<std::uint32_t>(metadata.cert_pem.size()));
    meta.insert(meta.end(), metadata.cert_pem.begin(), metadata.cert_pem.end());
    push_be32(static_cast<std::uint32_t>(metadata.key_pem.size()));
    meta.insert(meta.end(), metadata.key_pem.begin(), metadata.key_pem.end());
    const std::vector<std::uint8_t> bytes(cipher.begin(), cipher.end());
    return encode_sealed_container(StorageMode::openssl, meta, bytes);
}

inline Result<OpenSslMetadata> decode_openssl_metadata(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 312) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "truncated OpenSSL metadata");
    }
    OpenSslMetadata metadata{};
    std::memcpy(metadata.salt.data(), bytes.data(), metadata.salt.size());
    metadata.iterations = hrt_load_be32(bytes.data() + 32);
    std::size_t offset = 36;
    for (OwnSlot& slot : metadata.slots) {
        std::memcpy(slot.nonce.data(), bytes.data() + offset, slot.nonce.size());
        offset += slot.nonce.size();
        std::memcpy(slot.ciphertext.data(), bytes.data() + offset, slot.ciphertext.size());
        offset += slot.ciphertext.size();
        std::memcpy(slot.tag.data(), bytes.data() + offset, slot.tag.size());
        offset += slot.tag.size();
    }
    const std::uint32_t cert_len = hrt_load_be32(bytes.data() + offset);
    offset += 4;
    if (cert_len > bytes.size() - offset) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "truncated OpenSSL certificate");
    }
    metadata.cert_pem.assign(reinterpret_cast<const char*>(bytes.data() + offset), cert_len);
    offset += cert_len;
    if (bytes.size() - offset < 4) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "truncated OpenSSL key length");
    }
    const std::uint32_t key_len = hrt_load_be32(bytes.data() + offset);
    offset += 4;
    if (key_len != bytes.size() - offset) {
        return Result<OpenSslMetadata>::err(ErrorCode::corrupt_data, "invalid OpenSSL key length");
    }
    metadata.key_pem.assign(reinterpret_cast<const char*>(bytes.data() + offset), key_len);
    return encode_openssl_metadata(metadata);
}

inline Result<OpenSslOpenResult> open_openssl_envelope(std::string_view bytes,
                                                      std::string_view password,
                                                      const std::string& program = "openssl") {
    using namespace openssl_detail;
    OpenSslOpenResult result{};
    const auto container = decode_sealed_container(bytes);
    if (!container.ok() || container.value().mode != StorageMode::openssl) {
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    const auto metadata = decode_openssl_metadata(container.value().metadata);
    if (!metadata.ok()) {
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    if (password.empty()) {
        result.status = OpenSslOpenStatus::wrong_password;
        return Result<OpenSslOpenResult>::ok(result);
    }
    std::uint8_t base[32] = {};
    if (hrt_pbkdf2_hmac_sha256(base, reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), metadata.value().salt.data(),
                               metadata.value().salt.size(), metadata.value().iterations, 32) !=
        HRT_CRYPTO_OK) {
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    bool real = false;
    bool duress = false;
    bool bad = false;
    for (std::size_t i = 0; i < kOwnSlotCount; ++i) {
        std::uint8_t slot_key[32] = {};
        std::uint8_t aad[kSlotAadBytes + 1] = {};
        if (derive_slot_key(slot_key, base, static_cast<std::uint8_t>(i)) != HRT_CRYPTO_OK) {
            hrt_secure_zero(base, sizeof base);
            result.status = OpenSslOpenStatus::corrupt;
            return Result<OpenSslOpenResult>::ok(result);
        }
        make_slot_aad(aad, static_cast<std::uint8_t>(i));
        std::uint8_t token[kTokenBytes] = {};
        const hrt_status dec = hrt_aes256_gcm_decrypt(
            slot_key, metadata.value().slots[i].nonce.data(), aad, sizeof aad,
            metadata.value().slots[i].ciphertext.data(),
            metadata.value().slots[i].ciphertext.size(), token,
            metadata.value().slots[i].tag.data());
        hrt_secure_zero(slot_key, sizeof slot_key);
        if (dec != HRT_CRYPTO_OK) continue;
        static constexpr std::uint8_t kReal[8] = {'H', 'R', 'T', '1', 'R', 'E', 'A', 'L'};
        static constexpr std::uint8_t kWipe[8] = {'H', 'R', 'T', '1', 'W', 'I', 'P', 'E'};
        if (hrt_ct_equal(token, kReal, 8) == 1) {
            real = true;
        } else if (hrt_ct_equal(token, kWipe, 8) == 1 && is_all_zero(token + 8, 32)) {
            duress = true;
        } else {
            bad = true;
        }
        hrt_secure_zero(token, sizeof token);
    }
    hrt_secure_zero(base, sizeof base);
    if (bad || (real && duress)) {
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    if (duress) {
        result.status = OpenSslOpenStatus::duress;
        return Result<OpenSslOpenResult>::ok(result);
    }
    if (!real) {
        result.status = OpenSslOpenStatus::wrong_password;
        return Result<OpenSslOpenResult>::ok(result);
    }
    const std::string cipher(reinterpret_cast<const char*>(container.value().ciphertext.data()),
                             container.value().ciphertext.size());
    const auto plain = decrypt_cms(metadata.value().key_pem, cipher, password, program);
    if (!plain.ok()) {
        if (plain.error().code == ErrorCode::not_found) {
            return Result<OpenSslOpenResult>::err(plain.error().code, plain.error().message);
        }
        if (plain.error().code == ErrorCode::io_error) {
            return Result<OpenSslOpenResult>::err(plain.error().code, plain.error().message);
        }
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    const auto vault = decode_vault(plain.value());
    if (!vault.ok()) {
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    result.status = OpenSslOpenStatus::opened;
    result.vault = vault.value();
    result.has_metadata = true;
    result.metadata = metadata.value();
    return Result<OpenSslOpenResult>::ok(result);
}

inline Result<std::string> create_openssl_vault_bytes(const Vault& vault, std::string_view password,
                                                      std::optional<std::string_view> duress,
                                                      const std::string& program = "openssl") {
    using namespace openssl_detail;
    if (password.empty() || password.find('\n') != std::string_view::npos ||
        password.find('\r') != std::string_view::npos) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "invalid OpenSSL vault password");
    }
    if (duress.has_value()) {
        if (duress->empty() || *duress == password || duress->find('\n') != std::string_view::npos ||
            duress->find('\r') != std::string_view::npos) {
            return Result<std::string>::err(ErrorCode::invalid_argument, "invalid duress password");
        }
    }
    const auto probe = probe_openssl_cms(program);
    if (!probe.ok()) return Result<std::string>::err(probe.error().code, probe.error().message);
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<std::string>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto key_path = temp.path / "key.pem";
    const auto cert_path = temp.path / "cert.pem";
    std::string pass_line(password);
    pass_line.push_back('\n');
    const auto gen = run_process(program,
                                 {"genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:4096",
                                  "-aes-256-cbc", "-pass", "stdin", "-out", path_string(key_path)},
                                 pass_line);
    if (!gen.ok()) {
        wipe_string(pass_line);
        return Result<std::string>::err(gen.error().code, gen.error().message);
    }
    if (gen.value().exit_code != 0) {
        wipe_string(pass_line);
        return Result<std::string>::err(ErrorCode::unsupported, "OpenSSL RSA key generation failed");
    }
    const auto req = run_process(program,
                                 {"req", "-new", "-x509", "-key", path_string(key_path), "-passin",
                                  "stdin", "-subj", "/CN=hrt-vault", "-days", "3650", "-out",
                                  path_string(cert_path)},
                                 pass_line);
    wipe_string(pass_line);
    if (!req.ok()) return Result<std::string>::err(req.error().code, req.error().message);
    if (req.value().exit_code != 0) {
        return Result<std::string>::err(ErrorCode::unsupported, "OpenSSL certificate creation failed");
    }
    const auto key_pem = read_file(key_path);
    const auto cert_pem = read_file(cert_path);
    if (!key_pem.ok() || !cert_pem.ok()) {
        return Result<std::string>::err(ErrorCode::io_error, "cannot read generated OpenSSL key material");
    }
    OpenSslMetadata metadata{};
    metadata.iterations = kOwnPbkdf2Iterations;
    metadata.cert_pem = cert_pem.value();
    metadata.key_pem = key_pem.value();
    if (hrt_rng_bytes(metadata.salt.data(), metadata.salt.size()) != HRT_CRYPTO_OK) {
        return Result<std::string>::err(ErrorCode::internal, "random generator failed");
    }
    for (OwnSlot& slot : metadata.slots) {
        if (hrt_rng_bytes(slot.nonce.data(), slot.nonce.size()) != HRT_CRYPTO_OK ||
            hrt_rng_bytes(slot.ciphertext.data(), slot.ciphertext.size()) != HRT_CRYPTO_OK ||
            hrt_rng_bytes(slot.tag.data(), slot.tag.size()) != HRT_CRYPTO_OK) {
            return Result<std::string>::err(ErrorCode::internal, "random generator failed");
        }
    }
    std::uint8_t base[32] = {};
    if (hrt_pbkdf2_hmac_sha256(base, reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), metadata.salt.data(), metadata.salt.size(),
                               metadata.iterations, 32) != HRT_CRYPTO_OK) {
        return Result<std::string>::err(ErrorCode::internal, "KDF failed");
    }
    std::array<std::uint8_t, kTokenBytes> token{};
    std::memcpy(token.data(), "HRT1REAL", 8);
    if (hrt_rng_bytes(token.data() + 8, 32) != HRT_CRYPTO_OK) {
        hrt_secure_zero(base, sizeof base);
        return Result<std::string>::err(ErrorCode::internal, "random generator failed");
    }
    const auto real_slot = make_slot(metadata.slots[0], base, 0, token);
    hrt_secure_zero(token.data(), token.size());
    if (!real_slot.ok()) {
        hrt_secure_zero(base, sizeof base);
        return Result<std::string>::err(real_slot.error().code, real_slot.error().message);
    }
    if (duress.has_value()) {
        std::uint8_t duress_base[32] = {};
        if (hrt_pbkdf2_hmac_sha256(
                duress_base, reinterpret_cast<const std::uint8_t*>(duress->data()), duress->size(),
                metadata.salt.data(), metadata.salt.size(), metadata.iterations, 32) !=
            HRT_CRYPTO_OK) {
            hrt_secure_zero(base, sizeof base);
            return Result<std::string>::err(ErrorCode::internal, "duress KDF failed");
        }
        std::array<std::uint8_t, kTokenBytes> duress_token{};
        std::memcpy(duress_token.data(), "HRT1WIPE", 8);
        const auto duress_slot = make_slot(metadata.slots[1], duress_base, 1, duress_token);
        hrt_secure_zero(duress_base, sizeof duress_base);
        hrt_secure_zero(duress_token.data(), duress_token.size());
        if (!duress_slot.ok()) {
            hrt_secure_zero(base, sizeof base);
            return Result<std::string>::err(duress_slot.error().code, duress_slot.error().message);
        }
    }
    hrt_secure_zero(base, sizeof base);
    return seal_openssl_vault_with_metadata(vault, metadata, program);
}

}  // namespace hrt
