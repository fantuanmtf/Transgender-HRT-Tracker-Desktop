#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hrt/app/external_backend.h"
#include "hrt/base/result.h"
#include "hrt/crypto/rng_os.h"
#include "hrt/crypto/wipe.h"
#include "hrt/store/gpg_recipient.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace hrt {

enum class GpgOpenStatus { opened, corrupt };

struct GpgMetadata {
    std::string fingerprint;
};

struct GpgOpenResult {
    GpgOpenStatus status{GpgOpenStatus::corrupt};
    Vault vault;
    bool has_metadata{false};
    GpgMetadata metadata;
};

namespace gpg_detail {

inline std::string path_string(const std::filesystem::path& path) { return path.string(); }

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
        const auto candidate = base / ("hrt-gpg-" + suffix);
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

inline bool normalize_fingerprint(std::string_view input, std::string& out) {
    if (input.size() != 40 && input.size() != 64) return false;
    out.clear();
    out.reserve(input.size());
    for (char c : input) {
        if (c >= '0' && c <= '9') out.push_back(c);
        else if (c >= 'A' && c <= 'F') out.push_back(c);
        else if (c >= 'a' && c <= 'f') out.push_back(static_cast<char>(c - 'a' + 'A'));
        else return false;
    }
    return true;
}

inline std::string first_fingerprint(std::string_view listing) {
    std::size_t start = 0;
    while (start < listing.size()) {
        const std::size_t end = listing.find('\n', start);
        const std::string_view line =
            listing.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
        if (line.size() > 4 && line.substr(0, 4) == "fpr:") {
            std::size_t fields = 0;
            std::size_t field_start = 0;
            for (std::size_t i = 0; i <= line.size(); ++i) {
                if (i == line.size() || line[i] == ':') {
                    if (fields == 9) {
                        std::string value(line.substr(field_start, i - field_start));
                        std::string normalized;
                        if (normalize_fingerprint(value, normalized)) return normalized;
                        return {};
                    }
                    ++fields;
                    field_start = i + 1;
                }
            }
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return {};
}



inline std::string colon_field(std::string_view listing, std::string_view record, std::size_t index) {
    std::size_t start = 0;
    while (start < listing.size()) {
        const std::size_t end = listing.find('\n', start);
        const std::string_view line =
            listing.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
        if (line.size() > record.size() && line.substr(0, record.size()) == record &&
            line[record.size()] == ':') {
            std::size_t fields = 0;
            std::size_t field_start = 0;
            for (std::size_t i = 0; i <= line.size(); ++i) {
                if (i == line.size() || line[i] == ':') {
                    if (fields == index) {
                        return std::string(line.substr(field_start, i - field_start));
                    }
                    ++fields;
                    field_start = i + 1;
                }
            }
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return {};
}

inline Result<void> encrypt_payload(const std::string& program, std::string_view fingerprint,
                                    const std::filesystem::path& plain,
                                    const std::filesystem::path& cipher,
                                    const std::optional<std::filesystem::path>& homedir) {
    std::vector<std::string> args;
    args.push_back("--batch");
    args.push_back("--yes");
    if (homedir.has_value()) {
        args.push_back("--homedir");
        args.push_back(path_string(*homedir));
    }
    args.push_back("--require-pqc-encryption");
    args.push_back("--recipient");
    args.push_back(std::string(fingerprint));
    args.push_back("--output");
    args.push_back(path_string(cipher));
    args.push_back("--encrypt");
    args.push_back(path_string(plain));
    const auto run = run_process(program, args, {});
    if (!run.ok()) return Result<void>::err(run.error().code, run.error().message);
    if (run.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported,
                                 "GnuPG PQC encryption failed: recipient missing, revoked, or not PQC-capable");
    }
    return Result<void>::success();
}

inline Result<std::string> decrypt_payload(const std::string& program,
                                           const std::filesystem::path& cipher,
                                           const std::filesystem::path& plain,
                                           const std::optional<std::filesystem::path>& homedir) {
    std::vector<std::string> args = {"--batch", "--yes"};
    if (homedir.has_value()) {
        args.push_back("--homedir");
        args.push_back(path_string(*homedir));
    }
    args.push_back("--decrypt");
    args.push_back("--output");
    args.push_back(path_string(plain));
    args.push_back(path_string(cipher));
    const auto run = run_process(program, args, {});
    if (!run.ok()) return Result<std::string>::err(run.error().code, run.error().message);
    if (run.value().exit_code != 0) {
        return Result<std::string>::err(ErrorCode::corrupt_data, "GnuPG decryption failed");
    }
    return read_file(plain);
}

}  // namespace gpg_detail

inline Result<void> probe_gpg_pqc(const std::string& program = "gpg") {
    using namespace gpg_detail;
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<void>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto home = temp.path / "home";
    std::error_code ec;
    std::filesystem::create_directory(home, ec);
    if (ec) return Result<void>::err(ErrorCode::io_error, "cannot create probe GnuPG home");
#ifndef _WIN32
    (void)::chmod(home.c_str(), 0700);
#endif
    const auto gen = run_process(
        program,
        {"--batch", "--homedir", path_string(home), "--passphrase", "",
         "--quick-gen-key", "HRT Probe <probe@example.invalid>", "pqc", "default", "never"},
        {});
    if (!gen.ok()) return Result<void>::err(gen.error().code, gen.error().message);
    if (gen.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported, "GnuPG PQC key generation is unavailable");
    }
    const auto list = run_process(program,
                                  {"--batch", "--homedir", path_string(home), "--with-colons",
                                   "--list-keys"},
                                  {});
    if (!list.ok()) return Result<void>::err(list.error().code, list.error().message);
    if (list.value().exit_code != 0) {
        return Result<void>::err(ErrorCode::unsupported, "cannot inspect probe GnuPG key");
    }
    const std::string fingerprint = first_fingerprint(list.value().out);
    if (fingerprint.empty()) {
        return Result<void>::err(ErrorCode::unsupported, "probe GnuPG key has no fingerprint");
    }
    const auto plain = temp.path / "plain";
    const auto cipher = temp.path / "cipher";
    const auto out = temp.path / "out";
    if (!write_private_file(plain, "hrt-gpg-probe")) {
        return Result<void>::err(ErrorCode::io_error, "cannot write GnuPG probe input");
    }
    const auto enc = encrypt_payload(program, fingerprint, plain, cipher, home);
    if (!enc.ok()) return Result<void>::err(enc.error().code, enc.error().message);
    const auto dec = decrypt_payload(program, cipher, out, home);
    if (!dec.ok()) return Result<void>::err(dec.error().code, dec.error().message);
    if (dec.value() != "hrt-gpg-probe") {
        return Result<void>::err(ErrorCode::unsupported, "GnuPG PQC probe roundtrip mismatch");
    }
    (void)run_process("gpgconf", {"--homedir", path_string(home), "--kill", "all"}, {});
    return Result<void>::success();
}

inline Result<std::string> seal_gpg_vault_with_metadata(const Vault& vault,
                                                        const GpgMetadata& metadata,
                                                        const std::string& program = "gpg") {
    using namespace gpg_detail;
    std::string fingerprint;
    if (!normalize_fingerprint(metadata.fingerprint, fingerprint)) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "invalid GnuPG fingerprint");
    }
    const auto encoded = encode_vault(vault);
    if (!encoded.ok()) return Result<std::string>::err(encoded.error().code, encoded.error().message);
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<std::string>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto plain = temp.path / "plain.json";
    const auto cipher = temp.path / "cipher.gpg";
    if (!write_private_file(plain, encoded.value())) {
        return Result<std::string>::err(ErrorCode::io_error, "cannot write GnuPG temporary input");
    }
    const auto enc = encrypt_payload(program, fingerprint, plain, cipher, std::nullopt);
    if (!enc.ok()) return Result<std::string>::err(enc.error().code, enc.error().message);
    const auto data = read_file(cipher);
    if (!data.ok()) return Result<std::string>::err(data.error().code, data.error().message);
    const std::vector<std::uint8_t> meta(fingerprint.begin(), fingerprint.end());
    const std::vector<std::uint8_t> bytes(data.value().begin(), data.value().end());
    return encode_sealed_container(StorageMode::gpg_pqc, meta, bytes);
}

inline Result<std::string> create_gpg_vault_bytes(const Vault& vault, std::string_view fingerprint,
                                                  const std::string& program = "gpg") {
    using namespace gpg_detail;
    std::string normalized;
    if (!normalize_fingerprint(fingerprint, normalized)) {
        return Result<std::string>::err(ErrorCode::invalid_argument, "invalid GnuPG fingerprint");
    }
    const auto probe = probe_gpg_pqc(program);
    if (!probe.ok()) return Result<std::string>::err(probe.error().code, probe.error().message);
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<std::string>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto plain = temp.path / "plain";
    const auto cipher = temp.path / "cipher";
    if (!write_private_file(plain, "hrt-recipient-check")) {
        return Result<std::string>::err(ErrorCode::io_error, "cannot write recipient probe input");
    }
    const auto enc = encrypt_payload(program, normalized, plain, cipher, std::nullopt);
    if (!enc.ok()) {
        if (enc.error().code == ErrorCode::unsupported) {
            return Result<std::string>::err(ErrorCode::invalid_argument,
                                            "GnuPG recipient is missing, revoked, or not PQC-capable");
        }
        return Result<std::string>::err(enc.error().code, enc.error().message);
    }
    GpgMetadata metadata{normalized};
    return seal_gpg_vault_with_metadata(vault, metadata, program);
}

inline Result<GpgOpenResult> open_gpg_envelope(std::string_view bytes,
                                               const std::string& program = "gpg") {
    using namespace gpg_detail;
    GpgOpenResult result{};
    const auto container = decode_sealed_container(bytes);
    if (!container.ok() || container.value().mode != StorageMode::gpg_pqc) {
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    const std::string raw_meta(container.value().metadata.begin(), container.value().metadata.end());
    std::string fingerprint;
    if (!normalize_fingerprint(raw_meta, fingerprint)) {
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    const std::string cipher_text(container.value().ciphertext.begin(),
                                  container.value().ciphertext.end());
    auto temp_res = make_temp_dir();
    if (!temp_res.ok()) return Result<GpgOpenResult>::err(temp_res.error().code, temp_res.error().message);
    TempDir temp = std::move(temp_res.value());
    const auto cipher = temp.path / "cipher.gpg";
    const auto plain = temp.path / "plain.json";
    if (!write_private_file(cipher, cipher_text)) {
        return Result<GpgOpenResult>::err(ErrorCode::io_error, "cannot write GnuPG temporary input");
    }
    const auto allowed = recipient_keyids(program, fingerprint);
    if (!allowed.ok()) {
        if (allowed.error().code == ErrorCode::not_found || allowed.error().code == ErrorCode::io_error) {
            return Result<GpgOpenResult>::err(allowed.error().code, allowed.error().message);
        }
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    const auto actual = cipher_recipient_keyids(program, cipher);
    if (!actual.ok()) {
        if (actual.error().code == ErrorCode::not_found || actual.error().code == ErrorCode::io_error) {
            return Result<GpgOpenResult>::err(actual.error().code, actual.error().message);
        }
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    bool recipient_ok = !actual.value().empty();
    for (const std::string& keyid : actual.value()) {
        bool found = false;
        for (const std::string& allowed_id : allowed.value()) {
            if (keyid == allowed_id) {
                found = true;
                break;
            }
        }
        if (!found) {
            recipient_ok = false;
            break;
        }
    }
    if (!recipient_ok) {
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    auto dec = decrypt_payload(program, cipher, plain, std::nullopt);
    if (!dec.ok()) {
        if (dec.error().code == ErrorCode::not_found || dec.error().code == ErrorCode::io_error) {
            return Result<GpgOpenResult>::err(dec.error().code, dec.error().message);
        }
        const auto capability = probe_gpg_pqc(program);
        if (!capability.ok()) {
            return Result<GpgOpenResult>::err(capability.error().code, capability.error().message);
        }
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    const auto vault = decode_vault(dec.value());
    hrt_secure_zero(dec.value().data(), dec.value().size());
    if (!vault.ok()) {
        result.status = GpgOpenStatus::corrupt;
        return Result<GpgOpenResult>::ok(result);
    }
    result.status = GpgOpenStatus::opened;
    result.vault = vault.value();
    result.has_metadata = true;
    result.metadata.fingerprint = fingerprint;
    return Result<GpgOpenResult>::ok(result);
}

}  // namespace hrt
