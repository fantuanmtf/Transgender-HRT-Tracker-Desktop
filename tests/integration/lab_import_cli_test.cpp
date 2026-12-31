#if !defined(_WIN32)

#include <filesystem>
#include <fstream>
#include <iterator>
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
                     ("hrt-import-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}
std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}
void write_file(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}
}  // namespace

TEST(lab_import_success_appends_in_file_order_and_reports_count) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    ASSERT_TRUE(run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                         "--height-cm", "170", "--weight-kg", "65"}).exit_code == 0);
    ASSERT_TRUE(run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value",
                         "11", "--unit", "pg/mL", "--at", "2026-01-01T00:00:00Z"}).exit_code == 0);
    const auto csv = dir / "labs.csv";
    write_file(csv, "analyte,value,unit,at\n"
                    "testosterone,550,ng/dL,2026-01-14T08:00:00Z\n"
                    "\"estradiol\",\"100.50\",\"pg/mL\",\"2026-01-15T08:00:00Z\"\n");
    const auto r = run_cli({"--vault", v, "lab", "import", csv.string()});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Imported 2 lab(s).") != std::string::npos);
    const auto list = run_cli({"--vault", v, "lab", "list"});
    EXPECT_EQ(list.exit_code, 0);
    EXPECT_TRUE(list.out.find("5500.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(list.out.find("100.50 pg/mL") != std::string::npos);
    EXPECT_TRUE(list.out.find("11.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(list.out.find("1") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(lab_import_failure_is_all_or_nothing_plaintext_and_sealed) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    ASSERT_TRUE(run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                         "--height-cm", "170", "--weight-kg", "65"}).exit_code == 0);
    const auto bad = dir / "bad.csv";
    write_file(bad, "analyte,value,unit,at\n"
                    "estradiol,10,pg/mL,2026-01-01T00:00:00Z\n"
                    "estradiol,1.234,pg/mL,2026-01-02T00:00:00Z\n");
    const std::string before = read_file(v);
    const auto fail = run_cli({"--vault", v, "lab", "import", bad.string()});
    EXPECT_TRUE(fail.exit_code != 0);
    EXPECT_TRUE(fail.err.find("line 3") != std::string::npos);
    EXPECT_TRUE(read_file(v) == before);
    EXPECT_TRUE(run_cli({"--vault", v, "lab", "list"}).out.find("No labs recorded.") != std::string::npos);

    const auto sealed = (dir / "sealed.vault").string();
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code";
    ASSERT_TRUE(run_cli_with_input(
                    {"--vault", sealed, "key", "init", "--direction", "feminizing",
                     "--age", "28", "--height-cm", "170", "--weight-kg", "65"},
                    "1\n" + password + "\n" + password + "\n" + duress + "\n" +
                        duress + "\n")
                    .exit_code == 0);
    const std::string sealed_before = read_file(sealed);
    const auto sealed_fail = run_cli_with_input(
        {"--vault", sealed, "lab", "import", bad.string()}, password + "\n");
    EXPECT_TRUE(sealed_fail.exit_code != 0);
    EXPECT_TRUE(read_file(sealed) == sealed_before);
    std::filesystem::remove_all(dir);
}

#endif
