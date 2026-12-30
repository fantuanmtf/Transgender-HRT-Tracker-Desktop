#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#include "hrt/crypto/wipe_file.h"
#include "support/test.h"

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
using namespace hrt;

std::filesystem::path fresh_dir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("hrt-wipe-test-" + name);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}
void write_bytes(const std::filesystem::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    out << content;
}
std::string read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
std::size_t entry_count(const std::filesystem::path& dir) {
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        (void)entry;
        ++count;
    }
    return count;
}
}  // namespace

TEST(wipe_file_overwrites_and_removes) {
    const auto dir = fresh_dir("overwrite");
    const auto path = dir / "vault.json";
    write_bytes(path, "TOP-SECRET-VAULT-BYTES");
#ifndef _WIN32
    const auto link = dir / "hardlink.json";
    std::error_code ec;
    std::filesystem::create_hard_link(path, link, ec);
    EXPECT_FALSE(ec);
#endif
    const auto result = wipe_file_in_place(path);
    EXPECT_TRUE(result.ok());
    EXPECT_EQ(result.value(), WipeOutcome::overwritten);
    EXPECT_FALSE(std::filesystem::exists(path));
#ifndef _WIN32
    EXPECT_TRUE(std::filesystem::exists(link));
    EXPECT_TRUE(read_bytes(link).find("TOP-SECRET") == std::string::npos);
    EXPECT_EQ(std::filesystem::file_size(link), 0U);
    std::filesystem::remove(link);
#endif
    EXPECT_EQ(entry_count(dir), 0U);
    std::filesystem::remove_all(dir);
}

TEST(wipe_file_rejects_directories_and_symlinks) {
    const auto dir = fresh_dir("reject");
    EXPECT_FALSE(wipe_file_in_place(dir).ok());
#ifndef _WIN32
    const auto target = dir / "target.txt";
    const auto link = dir / "link.txt";
    write_bytes(target, "KEEP-ME");
    std::error_code ec;
    std::filesystem::create_symlink(target, link, ec);
    ASSERT_FALSE(ec);
    EXPECT_FALSE(wipe_file_in_place(link).ok());
    EXPECT_TRUE(std::filesystem::exists(target));
    EXPECT_EQ(read_bytes(target), "KEEP-ME");
    std::filesystem::remove(link);
    std::filesystem::remove(target);
#endif
    std::filesystem::remove_all(dir);
}

TEST(wipe_vault_store_removes_only_hrt_siblings) {
    const auto dir = fresh_dir("store");
    const auto primary = dir / "vault.json";
    const auto temp = dir / "vault.json.tmp.123";
    const auto backup = dir / "vault.json.bak";
    const auto unrelated = dir / "notes.txt";
    write_bytes(primary, "primary secret");
    write_bytes(temp, "temp secret");
    write_bytes(backup, "backup secret");
    write_bytes(unrelated, "unrelated");
    const auto result = wipe_vault_store(primary);
    EXPECT_TRUE(result.ok());
    EXPECT_EQ(result.value(), WipeOutcome::overwritten);
    EXPECT_FALSE(std::filesystem::exists(primary));
    EXPECT_FALSE(std::filesystem::exists(temp));
    EXPECT_FALSE(std::filesystem::exists(backup));
    EXPECT_TRUE(std::filesystem::exists(unrelated));
    EXPECT_EQ(read_bytes(unrelated), "unrelated");
    EXPECT_EQ(entry_count(dir), 1U);
    std::filesystem::remove_all(dir);
}

#ifndef _WIN32
TEST(wipe_file_quick_format_when_overwrite_fails) {
    if (::geteuid() == 0) return;
    const auto dir = fresh_dir("quick");
    const auto path = dir / "vault.json";
    write_bytes(path, "READ-ONLY-SECRET");
    ASSERT_EQ(::chmod(path.c_str(), 0400), 0);
    const auto result = wipe_file_in_place(path);
    EXPECT_TRUE(result.ok());
    EXPECT_EQ(result.value(), WipeOutcome::quick_format);
    EXPECT_FALSE(std::filesystem::exists(path));
    std::filesystem::remove_all(dir);
}

TEST(wipe_file_reports_failure_when_overwrite_and_unlink_fail) {
    if (::geteuid() == 0) return;
    const auto dir = fresh_dir("failure");
    const auto path = dir / "vault.json";
    write_bytes(path, "LOCKED-SECRET");
    ASSERT_EQ(::chmod(path.c_str(), 0400), 0);
    ASSERT_EQ(::chmod(dir.c_str(), 0500), 0);
    const auto result = wipe_file_in_place(path);
    EXPECT_FALSE(result.ok());
    ASSERT_EQ(::chmod(dir.c_str(), 0700), 0);
    ASSERT_EQ(::chmod(path.c_str(), 0600), 0);
    std::filesystem::remove_all(dir);
}
#endif
