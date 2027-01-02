#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/app/external_backend.h"
#include "hrt/store/gpg_backend.h"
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
struct EnvGuard {
    std::string saved_path;
    std::string saved_home;
    bool had_path{false};
    bool had_home{false};
    EnvGuard() {
        if (const char* p = std::getenv("PATH")) { had_path = true; saved_path = p; }
        if (const char* h = std::getenv("GNUPGHOME")) { had_home = true; saved_home = h; }
    }
    ~EnvGuard() {
        if (had_path) setenv("PATH", saved_path.c_str(), 1); else unsetenv("PATH");
        if (had_home) setenv("GNUPGHOME", saved_home.c_str(), 1); else unsetenv("GNUPGHOME");
    }
};
struct GnuPgHome {
    std::filesystem::path dir;
    explicit GnuPgHome(const std::string& name) {
        dir = std::filesystem::temp_directory_path() / ("hrt-gpg-test-" + name);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        setenv("GNUPGHOME", dir.c_str(), 1);
    }
    ~GnuPgHome() {
        (void)run_process("gpgconf", {"--homedir", dir.string(), "--kill", "all"}, {});
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};
std::string make_test_key() {
    const auto gen = run_process(
        "gpg", {"--batch", "--passphrase", "", "--quick-gen-key",
                "HRT GnuPG Test <hrt-gpg-test@example.invalid>", "pqc", "default", "never"}, {});
    EXPECT_TRUE(gen.ok());
    EXPECT_EQ(gen.value().exit_code, 0);
    const auto list = run_process("gpg", {"--batch", "--with-colons", "--list-keys"}, {});
    EXPECT_TRUE(list.ok());
    std::size_t start = 0;
    while (start <= list.value().out.size()) {
        const std::size_t end = list.value().out.find('\n', start);
        const std::string line = list.value().out.substr(
            start, end == std::string::npos ? std::string::npos : end - start);
        if (line.rfind("fpr:", 0) == 0) {
            std::vector<std::string> fields;
            std::size_t pos = 0;
            while (pos <= line.size()) {
                const std::size_t next = line.find(':', pos);
                fields.push_back(line.substr(pos, next == std::string::npos ? std::string::npos : next - pos));
                if (next == std::string::npos) break;
                pos = next + 1;
            }
            if (fields.size() > 9) return fields[9];
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return {};
}
}  // namespace

TEST(gpg_probe_with_installed_tool) {
    const auto probe = probe_gpg_pqc();
    if (!probe.ok() &&
        (probe.error().code == ErrorCode::not_found || probe.error().code == ErrorCode::unsupported)) {
        return;
    }
    EXPECT_TRUE(probe.ok());
}

TEST(gpg_probe_rejects_missing_and_fake_tools) {
    const auto dir = std::filesystem::temp_directory_path() / "hrt-gpg-path-test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    EnvGuard guard;
    setenv("PATH", dir.c_str(), 1);
    EXPECT_FALSE(probe_gpg_pqc().ok());
    const auto fake = dir / "gpg";
    {
        std::ofstream out(fake, std::ios::binary);
        out << "#!/bin/sh\nexit 1\n";
    }
    std::filesystem::permissions(fake, std::filesystem::perms::owner_all);
    setenv("PATH", dir.c_str(), 1);
    EXPECT_FALSE(probe_gpg_pqc().ok());
    std::filesystem::remove_all(dir, ec);
}

TEST(gpg_pqc_roundtrip_tamper_and_bad_recipient) {
    if (!probe_gpg_pqc().ok()) return;
    GnuPgHome home("roundtrip");
    const std::string fpr = make_test_key();
    ASSERT_FALSE(fpr.empty());
    const Vault vault = sample_vault();
    const auto sealed = create_gpg_vault_bytes(vault, fpr);
    ASSERT_TRUE(sealed.ok());
    const auto detected = detect_vault_mode(sealed.value());
    ASSERT_TRUE(detected.ok());
    EXPECT_EQ(detected.value(), StorageMode::gpg_pqc);

    const auto opened = open_gpg_envelope(sealed.value());
    ASSERT_TRUE(opened.ok());
    EXPECT_EQ(opened.value().status, GpgOpenStatus::opened);
    EXPECT_TRUE(opened.value().has_metadata);
    EXPECT_EQ(opened.value().metadata.fingerprint, fpr);
    EXPECT_EQ(opened.value().vault, vault);

    std::string tampered = sealed.value();
    tampered[tampered.size() - 1] = static_cast<char>(tampered.back() ^ 1);
    const auto bad = open_gpg_envelope(tampered);
    if (bad.ok()) EXPECT_EQ(bad.value().status, GpgOpenStatus::corrupt);

    const auto again = seal_gpg_vault_with_metadata(vault, opened.value().metadata);
    ASSERT_TRUE(again.ok());
    EXPECT_NE(sealed.value(), again.value());
    const auto reopened = open_gpg_envelope(again.value());
    ASSERT_TRUE(reopened.ok());
    EXPECT_EQ(reopened.value().status, GpgOpenStatus::opened);
    EXPECT_EQ(reopened.value().vault, vault);

    EXPECT_FALSE(create_gpg_vault_bytes(vault, "0000000000000000000000000000000000000000").ok());
    EXPECT_FALSE(create_gpg_vault_bytes(vault, "not-a-fingerprint").ok());
}
#endif
