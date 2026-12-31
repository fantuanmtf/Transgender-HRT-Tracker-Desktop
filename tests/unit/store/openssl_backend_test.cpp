#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "hrt/store/openssl_backend.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_store.h"
#include "support/test.h"

using namespace hrt;

#if !defined(_WIN32)
namespace {
Vault sample_vault() {
    return Vault{Profile{Direction::feminizing, 28, 1700, 65000},
                 {DoseEvent{1, "estradiol_oral", 2000, Instant{1767225600}}}};
}
struct PathGuard {
    std::string saved;
    bool had_path{false};
    PathGuard() {
        const char* value = std::getenv("PATH");
        if (value != nullptr) {
            had_path = true;
            saved = value;
        }
    }
    ~PathGuard() {
        if (had_path) setenv("PATH", saved.c_str(), 1);
        else unsetenv("PATH");
    }
};
}  // namespace

TEST(openssl_probe_with_installed_tool) {
    const auto probe = probe_openssl_cms();
    if (!probe.ok() &&
        (probe.error().code == ErrorCode::not_found || probe.error().code == ErrorCode::unsupported)) {
        return;  // runtime lacks OpenSSL CMS AES-256-GCM; integration tests skip below
    }
    EXPECT_TRUE(probe.ok());
}

TEST(openssl_probe_rejects_missing_and_fake_tools) {
    const auto dir = std::filesystem::temp_directory_path() / "hrt-ossl-path-test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    PathGuard guard;
    setenv("PATH", dir.c_str(), 1);
    EXPECT_FALSE(probe_openssl_cms().ok());

    const auto fake = dir / "openssl";
    {
        std::ofstream out(fake, std::ios::binary);
        out << "#!/bin/sh\nexit 1\n";
    }
    std::filesystem::permissions(fake, std::filesystem::perms::owner_all);
    setenv("PATH", dir.c_str(), 1);
    EXPECT_FALSE(probe_openssl_cms().ok());
    std::filesystem::remove_all(dir, ec);
}

TEST(openssl_cms_roundtrip_wrong_password_duress_and_tamper) {
    const auto probe = probe_openssl_cms();
    if (!probe.ok()) return;
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code 9876";
    const Vault vault = sample_vault();
    const auto sealed = create_openssl_vault_bytes(vault, password, duress);
    ASSERT_TRUE(sealed.ok());
    EXPECT_TRUE(detect_vault_mode(sealed.value()).ok());
    EXPECT_EQ(detect_vault_mode(sealed.value()).value(), StorageMode::openssl);

    const auto opened = open_openssl_envelope(sealed.value(), password);
    ASSERT_TRUE(opened.ok());
    EXPECT_EQ(opened.value().status, OpenSslOpenStatus::opened);
    EXPECT_TRUE(opened.value().has_metadata);
    EXPECT_EQ(opened.value().vault, vault);
    EXPECT_TRUE(opened.value().metadata.cert_pem.find("BEGIN CERTIFICATE") != std::string::npos);
    EXPECT_TRUE(opened.value().metadata.key_pem.find("BEGIN ENCRYPTED PRIVATE KEY") != std::string::npos);

    const auto wrong = open_openssl_envelope(sealed.value(), "not the password");
    ASSERT_TRUE(wrong.ok());
    EXPECT_EQ(wrong.value().status, OpenSslOpenStatus::wrong_password);

    const auto wipe = open_openssl_envelope(sealed.value(), duress);
    ASSERT_TRUE(wipe.ok());
    EXPECT_EQ(wipe.value().status, OpenSslOpenStatus::duress);
    EXPECT_FALSE(wipe.value().has_metadata);

    std::string tampered = sealed.value();
    tampered[tampered.size() - 1] = static_cast<char>(tampered.back() ^ 1);
    const auto bad = open_openssl_envelope(tampered, password);
    if (bad.ok()) EXPECT_EQ(bad.value().status, OpenSslOpenStatus::corrupt);

    const auto again = seal_openssl_vault_with_metadata(vault, opened.value().metadata, password);
    ASSERT_TRUE(again.ok());
    EXPECT_NE(sealed.value(), again.value());
    const auto reopened = open_openssl_envelope(again.value(), password);
    ASSERT_TRUE(reopened.ok());
    EXPECT_EQ(reopened.value().status, OpenSslOpenStatus::opened);
    EXPECT_EQ(reopened.value().vault, vault);
}

TEST(openssl_metadata_rejects_bad_arguments) {
    const auto dir = std::filesystem::temp_directory_path() / "hrt-ossl-unused";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    EXPECT_FALSE(create_openssl_vault_bytes(sample_vault(), "", std::nullopt).ok());
    const auto probe = probe_openssl_cms();
    if (probe.ok()) {
        EXPECT_FALSE(
            create_openssl_vault_bytes(sample_vault(), "password", "password").ok());
    }
    std::filesystem::remove_all(dir, ec);
}

TEST(openssl_cms_rejects_forged_payload_and_uses_strong_kdf) {
    if (!probe_openssl_cms().ok()) return;
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code 9876";
    const Vault vault = sample_vault();
    const auto sealed = create_openssl_vault_bytes(vault, password, duress);
    ASSERT_TRUE(sealed.ok());
    const auto opened = open_openssl_envelope(sealed.value(), password);
    ASSERT_TRUE(opened.ok());
    ASSERT_EQ(opened.value().status, OpenSslOpenStatus::opened);

    const auto dir = std::filesystem::temp_directory_path() / "hrt-ossl-forge-test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const auto cert = dir / "cert.pem";
    const auto plain = dir / "plain.json";
    const auto cipher = dir / "cipher.der";
    const auto key = dir / "key.pem";
    {
        std::ofstream out(cert, std::ios::binary);
        out << opened.value().metadata.cert_pem;
    }
    Vault forged = vault;
    forged.profile.age_years = 99;
    const std::string json = encode_vault(forged).value();
    {
        std::ofstream out(plain, std::ios::binary);
        out << json;
    }
    const auto enc = run_process("openssl",
                                 {"cms", "-encrypt", "-aes-256-gcm", "-binary", "-outform", "DER",
                                  "-in", plain.string(), "-out", cipher.string(), cert.string()},
                                 {});
    ASSERT_TRUE(enc.ok());
    ASSERT_EQ(enc.value().exit_code, 0);
    std::ifstream in(cipher, std::ios::binary);
    const std::string forged_cipher((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    const auto container = decode_sealed_container(sealed.value()).value();
    const auto forged_container = encode_sealed_container(
        StorageMode::openssl, container.metadata,
        std::vector<std::uint8_t>(forged_cipher.begin(), forged_cipher.end()));
    ASSERT_TRUE(forged_container.ok());
    const auto bad = open_openssl_envelope(forged_container.value(), password);
    if (bad.ok()) EXPECT_EQ(bad.value().status, OpenSslOpenStatus::corrupt);

    {
        std::ofstream out(key, std::ios::binary);
        out << opened.value().metadata.key_pem;
    }
    const auto asn1 = run_process("openssl", {"asn1parse", "-in", key.string()}, {});
    ASSERT_TRUE(asn1.ok());
    EXPECT_TRUE(asn1.value().out.find("0927C0") != std::string::npos);
    std::filesystem::remove_all(dir, ec);
}
#endif
