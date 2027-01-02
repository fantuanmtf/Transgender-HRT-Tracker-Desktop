#if !defined(_WIN32)

#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include "integration/cli_runner.h"
#include "support/test.h"

using hrt_test::run_cli;
using hrt_test::run_cli_with_input;

namespace {

std::filesystem::path make_temp_dir() {
    static int counter = 0;
    const auto dir = std::filesystem::temp_directory_path() /
                     ("hrt-journal-cli-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

void init_plain(const std::string& vault) {
    const auto r = run_cli({"--vault", vault, "init", "--direction", "feminizing", "--age", "28",
                            "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
}

}  // namespace

TEST(journal_cli_add_list_show_edit_remove_search) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    init_plain(v);
    auto r = run_cli({"--vault", v, "journal", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "No journal entries.\n");

    r = run_cli({"--vault", v, "journal", "add", "--text", "First note\nsecond line",
                 "--at", "2027-01-01T08:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Added journal entry 1.\n");
    r = run_cli({"--vault", v, "journal", "add", "--text", "\xE4\xBD\xA0\xE5\xA5\xBD Hello",
                 "--at", "2027-01-01T09:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Added journal entry 2.\n");

    r = run_cli({"--vault", v, "journal", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("ID") != std::string::npos);
    EXPECT_TRUE(r.out.find("PREVIEW") != std::string::npos);
    EXPECT_TRUE(r.out.find("First note\\nsecond line") != std::string::npos);
    EXPECT_TRUE(r.out.find("\xE4\xBD\xA0\xE5\xA5\xBD Hello") != std::string::npos);

    r = run_cli({"--vault", v, "journal", "show", "1"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "First note\nsecond line\n");
    r = run_cli({"--vault", v, "journal", "edit", "1", "--text", "Edited note"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Updated journal entry 1.\n");
    r = run_cli({"--vault", v, "journal", "show", "1"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Edited note\n");

    r = run_cli({"--vault", v, "journal", "search", "hello"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Hello") != std::string::npos);
    r = run_cli({"--vault", v, "journal", "search", "missing"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "No matching journal entries.\n");

    r = run_cli({"--vault", v, "journal", "remove", "1"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Removed journal entry 1.\n");
    r = run_cli({"--vault", v, "journal", "show", "1"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "journal", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Hello") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(journal_cli_validation) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    init_plain(v);

    auto r = run_cli({"--vault", v, "journal", "add", "--text", ""});
    EXPECT_NE(r.exit_code, 0);
    r = run_cli({"--vault", v, "journal", "add", "--text", std::string("\xFF", 1)});
    EXPECT_NE(r.exit_code, 0);
    r = run_cli({"--vault", v, "journal", "add", "--text", std::string(16385, 'a')});
    EXPECT_NE(r.exit_code, 0);
    r = run_cli({"--vault", v, "journal", "add"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "journal", "edit", "7", "--text", "x"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "journal", "remove", "0"});
    EXPECT_NE(r.exit_code, 0);
    r = run_cli({"--vault", v, "journal", "search"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "journal", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "No journal entries.\n");

    r = run_cli({"--vault", v, "journal", "add", "--text", "default time"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Added journal entry 1.") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(journal_cli_sealed_roundtrip_keeps_doses_and_labs) {
    const auto dir = make_temp_dir();
    const auto path = dir / "vault.json";
    const auto v = path.string();
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code 9876";
    auto r = run_cli_with_input(
        {"--vault", v, "key", "init", "--direction", "feminizing", "--age", "28",
         "--height-cm", "170.0", "--weight-kg", "65.000"},
        "1\n" + password + "\n" + password + "\n" + duress + "\n" + duress + "\n");
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli_with_input(
        {"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2", "--at",
         "2027-01-01T00:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli_with_input(
        {"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "123.45", "--unit",
         "pg/mL", "--at", "2027-01-02T08:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli_with_input(
        {"--vault", v, "journal", "add", "--text", "sealed note \xE4\xBD\xA0\xE5\xA5\xBD",
         "--at", "2027-01-02T09:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);
    {
        std::ifstream in(path, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
        EXPECT_FALSE(bytes.starts_with("{"));
    }

    auto show = run_cli_with_input({"--vault", v, "journal", "show", "1"}, password + "\n");
    EXPECT_EQ(show.exit_code, 0);
    EXPECT_TRUE(show.out.find("sealed note \xE4\xBD\xA0\xE5\xA5\xBD\n") != std::string::npos);
    EXPECT_TRUE(show.out.find(password) == std::string::npos);
    auto doses = run_cli_with_input({"--vault", v, "dose", "list"}, password + "\n");
    EXPECT_EQ(doses.exit_code, 0);
    EXPECT_TRUE(doses.out.find("estradiol_oral") != std::string::npos);
    auto labs = run_cli_with_input({"--vault", v, "lab", "list"}, password + "\n");
    EXPECT_EQ(labs.exit_code, 0);
    EXPECT_TRUE(labs.out.find("123.45 pg/mL") != std::string::npos);
    std::filesystem::remove_all(dir);
}

#endif
