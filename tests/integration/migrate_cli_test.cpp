#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "hrt/app/external_backend.h"
#include "hrt/store/gpg_backend.h"
#include "hrt/store/openssl_backend.h"
#include "hrt/store/vault_store.h"
#include "integration/cli_runner.h"
#include "support/test.h"

#if !defined(_WIN32)
using namespace hrt;

namespace {
std::filesystem::path fresh_dir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("hrt-migrate-" + name);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}
std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
std::string first_fingerprint(const std::string& listing) {
    std::size_t pos = 0;
    while (pos < listing.size()) {
        const std::size_t end = listing.find('\n', pos);
        const std::string line = listing.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        if (line.rfind("fpr:", 0) == 0) {
            std::size_t start = 0;
            int field = 0;
            while (start <= line.size()) {
                const std::size_t next = line.find(':', start);
                const std::string part = line.substr(start, next == std::string::npos ? std::string::npos : next - start);
                if (field == 9) return part;
                if (next == std::string::npos) break;
                start = next + 1;
                ++field;
            }
        }
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    return "";
}
bool init_plaintext(const std::filesystem::path& path) {
    const auto init = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "2\nyes\n");
    return init.exit_code == 0;
}
}  // namespace

TEST(key_migrate_plaintext_own_roundtrip_and_guards) {
    const auto dir = fresh_dir("own");
    const auto path = dir / "vault.json";
    ASSERT_TRUE(init_plaintext(path));
    const std::string original = read_file(path);
    const std::string password = "new vault pass 42";
    const std::string duress = "migrate duress 99";

    const auto to_own = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "own"},
        password + "\n" + password + "\n" + duress + "\n" + duress + "\n" + "yes\n" + "yes\n");
    EXPECT_EQ(to_own.exit_code, 0);
    EXPECT_TRUE(to_own.out.find("Migrated vault to own at") != std::string::npos);
    EXPECT_TRUE(to_own.out.find(password) == std::string::npos);
    EXPECT_TRUE(to_own.err.find(password) == std::string::npos);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::own_aes_rsa);
    EXPECT_TRUE(std::filesystem::exists(path.string() + ".bak"));
    EXPECT_EQ(read_file(path.string() + ".bak"), original);
    EXPECT_FALSE(std::filesystem::exists(path.string() + ".tmp.migrate"));

    const auto shown = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "profile", "show"}, password + "\n");
    EXPECT_EQ(shown.exit_code, 0);
    EXPECT_TRUE(shown.out.find("Direction: feminizing") != std::string::npos);

    const std::string before_plain = read_file(path);
    const auto to_plain = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "plaintext"},
        password + "\nyes\n");
    EXPECT_EQ(to_plain.exit_code, 0);
    EXPECT_TRUE(to_plain.out.find("Migrated vault to plaintext at") != std::string::npos);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::plaintext);
    EXPECT_EQ(read_file(path.string() + ".bak"), before_plain);
    const auto plain_shown = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "profile", "show"}, "");
    EXPECT_EQ(plain_shown.exit_code, 0);

    const std::string before_decline = read_file(path);
    const auto declined = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "own"},
        password + "\n" + password + "\n" + duress + "\n" + duress + "\n" + "no\n");
    EXPECT_EQ(declined.exit_code, 3);
    EXPECT_TRUE(declined.out.find("Aborted.") != std::string::npos);
    EXPECT_EQ(read_file(path), before_decline);
    EXPECT_FALSE(std::filesystem::exists(path.string() + ".tmp.migrate"));

    const auto same = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "plaintext"}, "");
    EXPECT_EQ(same.exit_code, 3);
    EXPECT_TRUE(same.err.find("already uses plaintext mode") != std::string::npos);
    EXPECT_EQ(read_file(path), before_decline);
    std::filesystem::remove_all(dir);
}

TEST(key_migrate_openssl_roundtrip_when_available) {
    if (!probe_openssl_cms().ok()) return;
    const auto dir = fresh_dir("openssl");
    const auto path = dir / "vault.json";
    ASSERT_TRUE(init_plaintext(path));
    const std::string password = "openssl migrate pass";
    const auto to_ssl = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "openssl"},
        password + "\n" + password + "\n\n" + "yes\n" + "yes\n");
    EXPECT_EQ(to_ssl.exit_code, 0);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::openssl);
    const auto shown = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "profile", "show"}, password + "\n");
    EXPECT_EQ(shown.exit_code, 0);
    EXPECT_TRUE(shown.out.find("Direction: feminizing") != std::string::npos);

    const auto to_plain = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "plaintext"},
        password + "\nyes\n");
    EXPECT_EQ(to_plain.exit_code, 0);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::plaintext);
    std::filesystem::remove_all(dir);
}

TEST(key_migrate_gpg_roundtrip_when_available) {
    if (!probe_gpg_pqc().ok()) return;
    const auto home = fresh_dir("gnupg");
    const auto work = fresh_dir("gpg");
    const char* old_home = std::getenv("GNUPGHOME");
    const std::string saved_home = old_home != nullptr ? old_home : "";
    const bool had_home = old_home != nullptr;
    setenv("GNUPGHOME", home.c_str(), 1);
    const auto gen = run_process(
        "gpg",
        {"--batch", "--passphrase", "", "--quick-gen-key",
         "HRT Migrate Test <hrt-migrate-test@example.invalid>", "pqc", "default", "never"},
        {});
    ASSERT_TRUE(gen.ok());
    ASSERT_EQ(gen.value().exit_code, 0);
    const auto listing = run_process("gpg", {"--batch", "--with-colons", "--list-keys"}, {});
    ASSERT_TRUE(listing.ok());
    const std::string fingerprint = first_fingerprint(listing.value().out);
    ASSERT_TRUE(!fingerprint.empty());
    const auto path = work / "vault.json";
    ASSERT_TRUE(init_plaintext(path));

    const auto to_gpg = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "gpg"},
        fingerprint + "\nyes\nyes\n");
    EXPECT_EQ(to_gpg.exit_code, 0);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::gpg_pqc);
    const auto shown = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "profile", "show"}, "");
    EXPECT_EQ(shown.exit_code, 0);
    EXPECT_TRUE(shown.out.find("Direction: feminizing") != std::string::npos);

    const auto to_plain = hrt_test::run_cli_with_input(
        {"--vault", path.string(), "key", "migrate", "--to", "plaintext"}, "yes\n");
    EXPECT_EQ(to_plain.exit_code, 0);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::plaintext);

    (void)run_process("gpgconf", {"--homedir", home.string(), "--kill", "all"}, {});
    if (had_home) setenv("GNUPGHOME", saved_home.c_str(), 1);
    else unsetenv("GNUPGHOME");
    std::filesystem::remove_all(work);
    std::filesystem::remove_all(home);
}
#endif
