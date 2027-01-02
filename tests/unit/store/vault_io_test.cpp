#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "hrt/app/vault_service.h"
#include "hrt/drugs/catalog.h"
#include "hrt/store/vault_io.h"
#include "hrt/store/vault_path.h"
#include "support/test.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace {

std::filesystem::path make_temp_dir() {
    std::error_code ec;
    const auto base = std::filesystem::temp_directory_path(ec);
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = base / ("hrt_vault_io_test_" + std::to_string(ticks));
    std::filesystem::remove_all(dir, ec);
    return dir;
}

}  // namespace

TEST(vault_file_roundtrip_permissions_and_unknown_drug) {
    const auto dir = make_temp_dir();
    const auto path = dir / "vault.json";
    hrt::Vault v{hrt::Profile{hrt::Direction::masculinizing, 30, 1750, 80000},
                 {hrt::DoseEvent{1, "testosterone_cypionate_im", 100000, hrt::Instant{1767225600}}}};
    EXPECT_TRUE(hrt::save_vault_file(path, v).ok());
    EXPECT_EQ(hrt::load_vault_file(path, hrt::all_drugs()).value().doses.size(), 1U);
#ifndef _WIN32
    struct stat st {};
    EXPECT_EQ(::stat(path.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 0777, 0600);
#endif
    hrt::Vault bad = v;
    bad.doses[0].drug_id = "unknown_drug";
    EXPECT_TRUE(hrt::save_vault_file(path, bad).ok());
    const auto loaded_bad = hrt::load_vault_file(path, hrt::all_drugs());
    EXPECT_EQ(loaded_bad.error().code, hrt::ErrorCode::not_found);
    EXPECT_TRUE(loaded_bad.error().message.find("1") != std::string::npos);
    EXPECT_TRUE(hrt::save_vault_file(path, v).ok());
    std::size_t entries = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        (void)entry;
        ++entries;
    }
    EXPECT_EQ(entries, 1U);
    std::filesystem::remove_all(dir);
}

TEST(vault_file_schema1_fixture_migrates_on_save) {
    const auto dir = make_temp_dir();
    std::filesystem::create_directories(dir);
    const auto path = dir / "vault.json";
    {
        std::ofstream out(path, std::ios::binary);
        out << "{\"schema\":1,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
               "\"height_mm\":1700,\"weight_g\":65000},\"doses\":[]}";
    }
    const auto loaded = hrt::load_vault_file(path, hrt::all_drugs());
    ASSERT_TRUE(loaded.ok());
    EXPECT_TRUE(loaded.value().labs.empty());
    ASSERT_TRUE(hrt::save_vault_file(path, loaded.value()).ok());
    const std::string saved = hrt::read_text_file(path).value();
    EXPECT_TRUE(saved.find("\"schema\":4") != std::string::npos);
    EXPECT_TRUE(saved.find("\"labs\":[]") != std::string::npos);
    EXPECT_TRUE(saved.find("\"journal\":[]") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(vault_file_errors_and_missing_parent_creation) {
    const auto dir = make_temp_dir();
    const auto path = dir / "nested" / "deeper" / "vault.json";
    hrt::Vault v{hrt::Profile{hrt::Direction::feminizing, 25, 1650, 60000}, {}};
    EXPECT_TRUE(hrt::save_vault_file(path, v).ok());
    EXPECT_TRUE(hrt::load_vault_file(path, hrt::all_drugs()).ok());

    const auto missing = hrt::load_vault_file(dir / "missing.json", hrt::all_drugs());
    EXPECT_EQ(missing.error().code, hrt::ErrorCode::io_error);

    const auto bad_path = dir / "bad.json";
    {
        std::ofstream out(bad_path, std::ios::binary);
        out << "{\"schema\":1,";
    }
    const auto corrupt = hrt::load_vault_file(bad_path, hrt::all_drugs());
    EXPECT_EQ(corrupt.error().code, hrt::ErrorCode::corrupt_data);

    const auto blocker = dir / "blocker";
    {
        std::ofstream out(blocker, std::ios::binary);
        out << "not a directory";
    }
    const auto blocked = hrt::save_vault_file(blocker / "vault.json", v);
    EXPECT_FALSE(blocked.ok());
    EXPECT_EQ(blocked.error().code, hrt::ErrorCode::io_error);
    std::filesystem::remove_all(dir);
}

#ifndef _WIN32
TEST(default_vault_path_honors_xdg_and_home) {
    const char* old_xdg = std::getenv("XDG_DATA_HOME");
    const char* old_home = std::getenv("HOME");
    const std::string saved_xdg = old_xdg ? old_xdg : "";
    const std::string saved_home = old_home ? old_home : "";
    const bool had_xdg = old_xdg != nullptr;
    const bool had_home = old_home != nullptr;

    ::setenv("XDG_DATA_HOME", "/tmp/hrt-xdg-test", 1);
    EXPECT_EQ(hrt::default_vault_path().value().string(), "/tmp/hrt-xdg-test/hrt/vault.json");
    ::setenv("XDG_DATA_HOME", "relative", 1);
    ::setenv("HOME", "/tmp/hrt-home-test", 1);
    EXPECT_EQ(hrt::default_vault_path().value().string(),
              "/tmp/hrt-home-test/.local/share/hrt/vault.json");

    if (had_xdg) {
        ::setenv("XDG_DATA_HOME", saved_xdg.c_str(), 1);
    } else {
        ::unsetenv("XDG_DATA_HOME");
    }
    if (had_home) {
        ::setenv("HOME", saved_home.c_str(), 1);
    } else {
        ::unsetenv("HOME");
    }
}
#endif
