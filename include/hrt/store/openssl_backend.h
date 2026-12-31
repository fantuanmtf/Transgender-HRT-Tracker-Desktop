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
#include "hrt/store/openssl_cms.h"
#include "hrt/store/openssl_metadata.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace hrt {

enum class OpenSslOpenStatus { opened, duress, wrong_password, corrupt };

struct OpenSslOpenResult {
    OpenSslOpenStatus status{OpenSslOpenStatus::corrupt};
    Vault vault;
    bool has_metadata{false};
    OpenSslMetadata metadata;
};



inline Result<void> probe_openssl_cms(const std::string& program = "openssl") {
    using namespace openssl_detail;
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<void>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto key = temp.path / "key.pem";
    const auto key_plain = temp.path / "key.plain";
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
                                  "-out", path_string(key_plain)},
                                 {});
    if (!gen.ok()) return Result<void>::err(gen.error().code, gen.error().message);
    if (gen.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported, "OpenSSL key generation is unavailable");
    }
    const auto protect = run_process(program,
                                     {"pkcs8", "-topk8", "-v2", "aes-256-cbc", "-iter", "600000",
                                      "-in", path_string(key_plain), "-out", path_string(key),
                                      "-passout", "stdin"},
                                     pass);
    if (!protect.ok()) return Result<void>::err(protect.error().code, protect.error().message);
    if (protect.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported,
                                 "OpenSSL PKCS#8 key encryption is unavailable");
    }
    {
        std::error_code cleanup_ec;
        std::filesystem::remove(key_plain, cleanup_ec);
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

inline Result<std::string> seal_openssl_vault_with_metadata(
    const Vault& vault, const OpenSslMetadata& metadata, std::string_view password,
    const std::string& program = "openssl") {
    using namespace openssl_detail;
    if (password.empty()) {
        return Result<std::string>::err(ErrorCode::invalid_argument,
                                        "OpenSSL vault password must not be empty");
    }
    const auto checked = encode_openssl_metadata(metadata);
    if (!checked.ok()) return Result<std::string>::err(checked.error().code, checked.error().message);
    auto encoded = encode_vault(vault);
    if (!encoded.ok()) return Result<std::string>::err(encoded.error().code, encoded.error().message);
    std::string cipher;
    const auto encrypted = encrypt_cms(metadata.cert_pem, encoded.value(), cipher, program);
    hrt_secure_zero(encoded.value().data(), encoded.value().size());
    if (!encrypted.ok()) return Result<std::string>::err(encrypted.error().code, encrypted.error().message);
    OpenSslMetadata final_meta = metadata;
    OpenSslMetadata zero_meta = metadata;
    for (OwnSlot& slot : zero_meta.slots) slot = OwnSlot{};
    const auto meta_zero = encode_openssl_metadata_bytes(zero_meta);
    if (!meta_zero.ok()) return Result<std::string>::err(meta_zero.error().code, meta_zero.error().message);
    const auto header = make_sealed_header(StorageMode::openssl,
                                           static_cast<std::uint32_t>(meta_zero.value().size()));
    std::uint8_t base[32] = {};
    std::uint8_t integrity[32] = {};
    std::array<std::uint8_t, 32> auth_tag{};
    if (hrt_pbkdf2_hmac_sha256(base, reinterpret_cast<const std::uint8_t*>(password.data()),
                               password.size(), metadata.salt.data(), metadata.salt.size(),
                               metadata.iterations, 32) != HRT_CRYPTO_OK ||
        derive_integrity_key(integrity, base) != HRT_CRYPTO_OK ||
        compute_openssl_auth_tag(auth_tag, integrity, header, meta_zero.value(), cipher) !=
            HRT_CRYPTO_OK) {
        hrt_secure_zero(base, sizeof base);
        hrt_secure_zero(integrity, sizeof integrity);
        return Result<std::string>::err(ErrorCode::internal, "OpenSSL integrity setup failed");
    }
    std::array<std::uint8_t, kTokenBytes> token{};
    std::memcpy(token.data(), "HRT1REAL", 8);
    std::memcpy(token.data() + 8, auth_tag.data(), 32);
    const auto real_slot = make_slot(final_meta.slots[0], base, 0, token);
    hrt_secure_zero(base, sizeof base);
    hrt_secure_zero(integrity, sizeof integrity);
    hrt_secure_zero(token.data(), token.size());
    if (!real_slot.ok()) {
        return Result<std::string>::err(real_slot.error().code, real_slot.error().message);
    }
    const auto meta = encode_openssl_metadata_bytes(final_meta);
    if (!meta.ok()) return Result<std::string>::err(meta.error().code, meta.error().message);
    const std::vector<std::uint8_t> bytes(cipher.begin(), cipher.end());
    return encode_sealed_container(StorageMode::openssl, meta.value(), bytes);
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
    std::array<std::uint8_t, 32> real_tag{};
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
            if (real) {
                bad = true;
            } else {
                real = true;
                std::memcpy(real_tag.data(), token + 8, 32);
            }
        } else if (hrt_ct_equal(token, kWipe, 8) == 1 && is_all_zero(token + 8, 32)) {
            duress = true;
        } else {
            bad = true;
        }
        hrt_secure_zero(token, sizeof token);
    }
    if (bad || (real && duress)) {
        hrt_secure_zero(base, sizeof base);
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    if (duress) {
        hrt_secure_zero(base, sizeof base);
        result.status = OpenSslOpenStatus::duress;
        return Result<OpenSslOpenResult>::ok(result);
    }
    if (!real) {
        hrt_secure_zero(base, sizeof base);
        result.status = OpenSslOpenStatus::wrong_password;
        return Result<OpenSslOpenResult>::ok(result);
    }
    const std::string cipher(reinterpret_cast<const char*>(container.value().ciphertext.data()),
                             container.value().ciphertext.size());
    OpenSslMetadata zero_meta = metadata.value();
    for (OwnSlot& slot : zero_meta.slots) slot = OwnSlot{};
    const auto meta_zero = encode_openssl_metadata_bytes(zero_meta);
    std::uint8_t integrity[32] = {};
    std::array<std::uint8_t, 32> expected{};
    bool auth_ok = meta_zero.ok() &&
                   derive_integrity_key(integrity, base) == HRT_CRYPTO_OK &&
                   compute_openssl_auth_tag(
                       expected, integrity,
                       make_sealed_header(StorageMode::openssl,
                                          static_cast<std::uint32_t>(meta_zero.value().size())),
                       meta_zero.value(), cipher) == HRT_CRYPTO_OK &&
                   hrt_ct_equal(real_tag.data(), expected.data(), 32) == 1;
    hrt_secure_zero(base, sizeof base);
    hrt_secure_zero(integrity, sizeof integrity);
    if (!auth_ok) {
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    auto plain = decrypt_cms(metadata.value().key_pem, cipher, password, program);
    if (!plain.ok()) {
        if (plain.error().code == ErrorCode::not_found) {
            return Result<OpenSslOpenResult>::err(plain.error().code, plain.error().message);
        }
        if (plain.error().code == ErrorCode::io_error) {
            return Result<OpenSslOpenResult>::err(plain.error().code, plain.error().message);
        }
        const auto capability = probe_openssl_cms(program);
        if (!capability.ok()) {
            return Result<OpenSslOpenResult>::err(capability.error().code, capability.error().message);
        }
        result.status = OpenSslOpenStatus::corrupt;
        return Result<OpenSslOpenResult>::ok(result);
    }
    const auto vault = decode_vault(plain.value());
    hrt_secure_zero(plain.value().data(), plain.value().size());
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
    const auto key_plain_path = temp.path / "key.plain";
    const auto cert_path = temp.path / "cert.pem";
    std::string pass_line(password);
    pass_line.push_back('\n');
    const auto gen = run_process(program,
                                 {"genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:4096",
                                  "-out", path_string(key_plain_path)},
                                 {});
    if (!gen.ok()) {
        wipe_string(pass_line);
        return Result<std::string>::err(gen.error().code, gen.error().message);
    }
    if (gen.value().exit_code != 0) {
        wipe_string(pass_line);
        return Result<std::string>::err(ErrorCode::unsupported, "OpenSSL RSA key generation failed");
    }
    const auto protect = run_process(program,
                                     {"pkcs8", "-topk8", "-v2", "aes-256-cbc", "-iter", "600000",
                                      "-in", path_string(key_plain_path), "-out", path_string(key_path),
                                      "-passout", "stdin"},
                                     pass_line);
    if (!protect.ok()) {
        wipe_string(pass_line);
        return Result<std::string>::err(protect.error().code, protect.error().message);
    }
    if (protect.value().exit_code != 0) {
        wipe_string(pass_line);
        return Result<std::string>::err(ErrorCode::unsupported,
                                        "OpenSSL PKCS#8 key encryption failed");
    }
    {
        std::error_code cleanup_ec;
        std::filesystem::remove(key_plain_path, cleanup_ec);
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
    if (duress.has_value()) {
        std::uint8_t duress_base[32] = {};
        if (hrt_pbkdf2_hmac_sha256(
                duress_base, reinterpret_cast<const std::uint8_t*>(duress->data()), duress->size(),
                metadata.salt.data(), metadata.salt.size(), metadata.iterations, 32) !=
            HRT_CRYPTO_OK) {
            return Result<std::string>::err(ErrorCode::internal, "duress KDF failed");
        }
        std::array<std::uint8_t, kTokenBytes> duress_token{};
        std::memcpy(duress_token.data(), "HRT1WIPE", 8);
        const auto duress_slot = make_slot(metadata.slots[1], duress_base, 1, duress_token);
        hrt_secure_zero(duress_base, sizeof duress_base);
        hrt_secure_zero(duress_token.data(), duress_token.size());
        if (!duress_slot.ok()) {
            return Result<std::string>::err(duress_slot.error().code, duress_slot.error().message);
        }
    }
    return seal_openssl_vault_with_metadata(vault, metadata, password, program);
}

}  // namespace hrt
