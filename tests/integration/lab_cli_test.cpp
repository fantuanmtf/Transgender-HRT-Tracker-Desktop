#if !defined(_WIN32)

#include <filesystem>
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
                     ("hrt-lab-cli-test-" + std::to_string(::getpid()) + "-" +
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

TEST(lab_cli_add_list_remove) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    init_plain(v);
    auto r = run_cli({"--vault", v, "lab", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "No labs recorded.\n");

    r = run_cli({"--vault", v, "lab", "add", "--analyte", "testosterone", "--value", "550",
                 "--unit", "ng/dL", "--at", "2026-01-14T08:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Added lab 1: testosterone 5500.00 pg/mL at 2026-01-14T08:00:00Z\n");

    r = run_cli({"--vault", v, "lab", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("ID") != std::string::npos);
    EXPECT_TRUE(r.out.find("AT (UTC)") != std::string::npos);
    EXPECT_TRUE(r.out.find("VALUE") != std::string::npos);
    EXPECT_TRUE(r.out.find("5500.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(r.out.find("2026-01-14T08:00:00Z") != std::string::npos);

    r = run_cli({"--vault", v, "lab", "remove", "1"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Removed lab 1.\n");

    r = run_cli({"--vault", v, "lab", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "No labs recorded.\n");
    std::filesystem::remove_all(dir);
}

TEST(lab_cli_validation_and_id_reuse) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    init_plain(v);

    auto r = run_cli({"--vault", v, "lab", "add", "--analyte", "testosterone", "--value", "550",
                      "--unit", "ng/dL", "--at", "2026-01-14T08:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Added lab 1:") != std::string::npos);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "123.45",
                 "--unit", "pg/mL", "--at", "2026-01-15T08:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Added lab 2:") != std::string::npos);
    r = run_cli({"--vault", v, "lab", "remove", "2"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "prolactin", "--value", "12.3",
                 "--unit", "ng/mL", "--at", "2026-01-16T08:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "Added lab 2: prolactin 12.30 ng/mL at 2026-01-16T08:00:00Z\n");

    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "123.456",
                 "--unit", "pg/mL", "--at", "2026-01-14T08:00:00Z"});
    EXPECT_NE(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "1",
                 "--unit", "ng/mL", "--at", "2026-01-14T08:00:00Z"});
    EXPECT_NE(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "remove", "99"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "lab", "remove", "0"});
    EXPECT_NE(r.exit_code, 0);
    std::filesystem::remove_all(dir);
}

TEST(lab_cli_sealed_own_roundtrip_keeps_doses) {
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
         "2026-01-01T00:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli_with_input(
        {"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "123.45", "--unit",
         "pg/mL", "--at", "2026-01-02T08:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli_with_input(
        {"--vault", v, "lab", "add", "--analyte", "testosterone", "--value", "50", "--unit",
         "ng/dL", "--at", "2026-01-03T08:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);

    auto list = run_cli_with_input({"--vault", v, "lab", "list"}, password + "\n");
    EXPECT_EQ(list.exit_code, 0);
    EXPECT_TRUE(list.out.find("123.45 pg/mL") != std::string::npos);
    EXPECT_TRUE(list.out.find("500.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(list.out.find(password) == std::string::npos);

    auto labs_after = list.out;
    auto remove = run_cli_with_input({"--vault", v, "lab", "remove", "1"}, password + "\n");
    EXPECT_EQ(remove.exit_code, 0);
    auto doses = run_cli_with_input({"--vault", v, "dose", "list"}, password + "\n");
    EXPECT_EQ(doses.exit_code, 0);
    EXPECT_TRUE(doses.out.find("estradiol_oral") != std::string::npos);
    EXPECT_TRUE(doses.out.find("2 mg") != std::string::npos);
    auto remaining = run_cli_with_input({"--vault", v, "lab", "list"}, password + "\n");
    EXPECT_EQ(remaining.exit_code, 0);
    EXPECT_TRUE(remaining.out.find("500.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(remaining.out.find("123.45 pg/mL") == std::string::npos);
    EXPECT_FALSE(labs_after.empty());
    std::filesystem::remove_all(dir);
}

#endif
