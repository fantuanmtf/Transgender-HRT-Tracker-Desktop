#if !defined(_WIN32)

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

#include "hrt/store/vault_codec.h"
#include "hrt/app/external_backend.h"
#include "hrt/store/gpg_backend.h"
#include "hrt/store/openssl_backend.h"
#include "hrt/store/vault_store.h"
#include "support/test.h"
#include "integration/cli_runner.h"

using namespace hrt;
using hrt_test::run_cli_with_input;

namespace {

std::filesystem::path fresh_dir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("hrt-key-cli-test-" + name);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    return dir;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

}  // namespace

TEST(key_init_plaintext_requires_exact_yes) {
    const auto dir = fresh_dir("plain");
    const auto path = dir / "vault.json";
    const auto path_arg = path.string();
    const auto declined = run_cli_with_input(
        {"--vault", path_arg, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "2\nno\n");
    EXPECT_EQ(declined.exit_code, 3);
    EXPECT_TRUE(declined.out.find("WARNING") != std::string::npos);
    EXPECT_TRUE(declined.out.find("plaintext") != std::string::npos);
    EXPECT_FALSE(std::filesystem::exists(path));

    const auto accepted = run_cli_with_input(
        {"--vault", path_arg, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "2\nyes\n");
    EXPECT_EQ(accepted.exit_code, 0);
    EXPECT_TRUE(accepted.out.find("Created vault at") != std::string::npos);
    EXPECT_TRUE(std::filesystem::exists(path));
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::plaintext);
    struct stat st {};
    EXPECT_EQ(::stat(path.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 0777, 0600);
    std::filesystem::remove_all(dir);
}

TEST(key_init_own_roundtrip_wrong_password_and_duress) {
    const auto dir = fresh_dir("own");
    const auto path = dir / "vault.json";
    const auto path_arg = path.string();
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code 9876";
    const auto init = run_cli_with_input(
        {"--vault", path_arg, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "1\n" + password + "\n" + password + "\n" + duress + "\n" + duress + "\n");
    EXPECT_EQ(init.exit_code, 0);
    EXPECT_TRUE(init.out.find("Created vault at") != std::string::npos);
    EXPECT_TRUE(init.out.find(password) == std::string::npos);
    EXPECT_TRUE(init.out.find(duress) == std::string::npos);
    EXPECT_TRUE(init.err.find(password) == std::string::npos);
    EXPECT_TRUE(init.err.find(duress) == std::string::npos);
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::own_aes_rsa);
    struct stat st {};
    EXPECT_EQ(::stat(path.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 0777, 0600);
    const std::string sealed_before = read_file(path);

    const auto wrong = run_cli_with_input({"--vault", path_arg, "profile", "show"},
                                          "wrong password\n");
    EXPECT_EQ(wrong.exit_code, 3);
    EXPECT_TRUE(wrong.out.find("wrong password") == std::string::npos);
    EXPECT_TRUE(wrong.err.find("wrong password") == std::string::npos);
    EXPECT_EQ(read_file(path), sealed_before);

    const auto profile = run_cli_with_input({"--vault", path_arg, "profile", "show"},
                                            password + "\n");
    EXPECT_EQ(profile.exit_code, 0);
    EXPECT_TRUE(profile.out.find("Direction: feminizing") != std::string::npos);
    EXPECT_TRUE(profile.out.find("Height: 170.0 cm") != std::string::npos);
    EXPECT_TRUE(profile.out.find(password) == std::string::npos);
    EXPECT_TRUE(profile.err.find(password) == std::string::npos);

    const auto dose = run_cli_with_input(
        {"--vault", path_arg, "dose", "add", "--drug", "estradiol_oral", "--mg", "2", "--at",
         "2026-01-01T00:00:00Z"},
        password + "\n");
    EXPECT_EQ(dose.exit_code, 0);
    EXPECT_TRUE(dose.out.find("Added dose 1") != std::string::npos);
    EXPECT_TRUE(dose.out.find(password) == std::string::npos);

    const auto forecast = run_cli_with_input(
        {"--vault", path_arg, "forecast", "--from", "2026-01-01T00:00:00Z", "--to",
         "2026-01-02T00:00:00Z", "--step", "6h"},
        password + "\n");
    EXPECT_EQ(forecast.exit_code, 0);
    EXPECT_TRUE(forecast.out.find("ESTRADIOL") != std::string::npos);
    EXPECT_TRUE(forecast.out.find("Model estimate only. Not medical advice.") != std::string::npos);

    const std::string before_refused = read_file(path);
    const auto existing = run_cli_with_input(
        {"--vault", path_arg, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "");
    EXPECT_EQ(existing.exit_code, 3);
    EXPECT_TRUE(existing.err.find("already exists") != std::string::npos);
    EXPECT_EQ(read_file(path), before_refused);

    const auto duress_path = dir / "duress.json";
    std::filesystem::copy_file(path, duress_path);
    {
        std::ofstream temp_out(duress_path.string() + ".tmp.123", std::ios::binary);
        temp_out << "temporary";
        std::ofstream backup_out(duress_path.string() + ".bak", std::ios::binary);
        backup_out << "backup";
        std::ofstream notes_out(dir / "notes.txt", std::ios::binary);
        notes_out << "keep";
    }
    const auto wiped = run_cli_with_input({"--vault", duress_path.string(), "profile", "show"},
                                          duress + "\n");
    EXPECT_EQ(wiped.exit_code, 3);
    EXPECT_TRUE(wiped.out.find(duress) == std::string::npos);
    EXPECT_TRUE(wiped.err.find(duress) == std::string::npos);
    EXPECT_FALSE(std::filesystem::exists(duress_path));
    EXPECT_FALSE(std::filesystem::exists(duress_path.string() + ".tmp.123"));
    EXPECT_FALSE(std::filesystem::exists(duress_path.string() + ".bak"));
    EXPECT_TRUE(std::filesystem::exists(dir / "notes.txt"));
    EXPECT_EQ(read_file(dir / "notes.txt"), std::string("keep"));

    const auto original = run_cli_with_input({"--vault", path_arg, "profile", "show"},
                                             password + "\n");
    EXPECT_EQ(original.exit_code, 0);
    std::filesystem::remove_all(dir);
}

TEST(key_init_openssl_roundtrip_and_duress) {
    if (!probe_openssl_cms().ok()) return;
    const auto dir = fresh_dir("key-ossl");
    const auto path = dir / "vault.json";
    const std::string path_arg = path.string();
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code 9876";
    const std::string init_input =
        "4\n" + password + "\n" + password + "\n" + duress + "\n" + duress + "\n";
    const auto created = run_cli_with_input(
        {"--vault", path_arg, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        init_input);
    EXPECT_EQ(created.exit_code, 0);
    EXPECT_TRUE(created.out.find("Created vault at") != std::string::npos);
    EXPECT_TRUE(created.out.find(password) == std::string::npos);
    EXPECT_TRUE(created.out.find(duress) == std::string::npos);
    EXPECT_TRUE(created.err.find(password) == std::string::npos);
    EXPECT_TRUE(created.err.find(duress) == std::string::npos);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::openssl);
    struct stat st{};
    ASSERT_EQ(::stat(path.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 0777, 0600);

    const std::string sealed_before = read_file(path);
    const auto wrong = run_cli_with_input(
        {"--vault", path_arg, "profile", "show"}, "not the password\n");
    EXPECT_EQ(wrong.exit_code, 3);
    EXPECT_TRUE(wrong.out.find("not the password") == std::string::npos);
    EXPECT_TRUE(wrong.err.find("not the password") == std::string::npos);
    EXPECT_EQ(read_file(path), sealed_before);

    const auto shown = run_cli_with_input({"--vault", path_arg, "profile", "show"},
                                          password + "\n");
    EXPECT_EQ(shown.exit_code, 0);
    EXPECT_TRUE(shown.out.find("Direction: feminizing") != std::string::npos);
    EXPECT_TRUE(shown.out.find(password) == std::string::npos);

    const auto duress_path = dir / "duress.json";
    std::filesystem::copy_file(path, duress_path);
    const auto wiped = run_cli_with_input({"--vault", duress_path.string(), "profile", "show"},
                                          duress + "\n");
    EXPECT_EQ(wiped.exit_code, 3);
    EXPECT_FALSE(std::filesystem::exists(duress_path));
    EXPECT_TRUE(wiped.out.find(duress) == std::string::npos);
    EXPECT_TRUE(wiped.err.find(duress) == std::string::npos);

    const auto original = run_cli_with_input({"--vault", path_arg, "profile", "show"},
                                             password + "\n");
    EXPECT_EQ(original.exit_code, 0);
    std::filesystem::remove_all(dir);
}

TEST(key_init_gpg_pqc_roundtrip) {
    if (!probe_gpg_pqc().ok()) return;
    const auto dir = fresh_dir("key-gpg");
    const auto home = dir / "gnupg";
    std::filesystem::create_directories(home);
    std::filesystem::permissions(home, std::filesystem::perms::owner_all);
    const char* old_home = std::getenv("GNUPGHOME");
    const bool had_home = old_home != nullptr;
    const std::string saved_home = had_home ? old_home : "";
    setenv("GNUPGHOME", home.string().c_str(), 1);
    const auto gen = run_process(
        "gpg",
        {"--batch", "--passphrase", "", "--quick-gen-key",
         "HRT GnuPG Test <hrt-gpg-test@example.invalid>", "pqc", "default", "never"},
        {});
    const auto keys = run_process("gpg", {"--batch", "--with-colons", "--list-keys"}, {});
    std::string fingerprint;
    if (keys.ok()) {
        std::size_t start = 0;
        while (start < keys.value().out.size()) {
            const std::size_t end = keys.value().out.find('\n', start);
            const std::string line = keys.value().out.substr(
                start, end == std::string::npos ? std::string::npos : end - start);
            if (line.rfind("fpr:", 0) == 0) {
                std::size_t field = 0;
                std::size_t pos = 0;
                while (pos <= line.size()) {
                    const std::size_t next = line.find(':', pos);
                    const std::string token = line.substr(
                        pos, next == std::string::npos ? std::string::npos : next - pos);
                    if (field == 9) fingerprint = token;
                    if (next == std::string::npos) break;
                    pos = next + 1;
                    ++field;
                }
                if (!fingerprint.empty()) break;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    ASSERT_TRUE(gen.ok());
    ASSERT_EQ(gen.value().exit_code, 0);
    ASSERT_TRUE(keys.ok());
    ASSERT_EQ(keys.value().exit_code, 0);
    ASSERT_FALSE(fingerprint.empty());

    const auto work = fresh_dir("key-gpg-vault");
    const auto path = work / "vault.json";
    const std::string path_arg = path.string();
    const auto created = run_cli_with_input(
        {"--vault", path_arg, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "3\n" + fingerprint + "\n");
    EXPECT_EQ(created.exit_code, 0);
    EXPECT_TRUE(created.out.find("Created vault at") != std::string::npos);
    ASSERT_TRUE(detect_vault_file_mode(path).ok());
    EXPECT_EQ(detect_vault_file_mode(path).value(), StorageMode::gpg_pqc);
    struct stat st{};
    ASSERT_EQ(::stat(path.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 0777, 0600);

    setenv("GNUPGHOME", home.string().c_str(), 1);
    const auto shown = hrt_test::run_cli({"--vault", path_arg, "profile", "show"});
    (void)run_process("gpgconf", {"--kill", "all"}, {});
    if (had_home) setenv("GNUPGHOME", saved_home.c_str(), 1);
    else unsetenv("GNUPGHOME");
    EXPECT_EQ(shown.exit_code, 0);
    EXPECT_TRUE(shown.out.find("Direction: feminizing") != std::string::npos);
    std::filesystem::remove_all(work);
    std::filesystem::remove_all(dir);
}

#endif
