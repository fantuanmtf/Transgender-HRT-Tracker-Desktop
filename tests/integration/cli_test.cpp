#if !defined(_WIN32)

#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "integration/cli_runner.h"
#include "support/test.h"

using hrt_test::run_cli;

namespace {

std::filesystem::path make_temp_dir() {
    static int counter = 0;
    const auto dir = std::filesystem::temp_directory_path() /
                     ("hrt-cli-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::size_t count_occurrences(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    std::size_t position = 0;
    while ((position = text.find(needle, position)) != std::string::npos) {
        ++count;
        position += needle.size();
    }
    return count;
}

}  // namespace

TEST(cli_full_plaintext_flow) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "version"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("hrt 0.1.0") != std::string::npos);
    r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                 "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Created vault") != std::string::npos);
    r = run_cli({"--vault", v, "profile", "show"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Direction: feminizing") != std::string::npos);
    EXPECT_TRUE(r.out.find("Age: 28 years") != std::string::npos);
    EXPECT_TRUE(r.out.find("Height: 170.0 cm") != std::string::npos);
    EXPECT_TRUE(r.out.find("Weight: 65.000 kg") != std::string::npos);
    r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                 "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 3);
    EXPECT_TRUE(r.err.find("already exists") != std::string::npos);
    r = run_cli({"--vault", v, "drugs"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("TRANSFEM") != std::string::npos);
    EXPECT_TRUE(r.out.find("TRANSFEM") < r.out.find("TRANSMASC"));
    EXPECT_TRUE(r.out.find("testosterone_cypionate_im") != std::string::npos);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-02T00:00:00Z", "--every", "7d", "--count", "3"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("estradiol_oral") != std::string::npos);
    EXPECT_TRUE(r.out.find("2 mg") != std::string::npos);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-03T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("TIME (UTC)") != std::string::npos);
    EXPECT_TRUE(r.out.find("Model estimate only. Not medical advice.") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(cli_large_dose_saturates_and_formats_max) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_sublingual", "--mg",
                 "9000000000000", "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_FALSE(r.out.find("ceiling") != std::string::npos);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-01T12:00:00Z", "--step", "6h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("2147483648.00 pg/mL [capped]") != std::string::npos);
    EXPECT_FALSE(r.out.find("[capped] [capped]") != std::string::npos);
    EXPECT_FALSE(r.out.find("[[capped]]") != std::string::npos);
    EXPECT_EQ(count_occurrences(r.out, "[capped]"),
              count_occurrences(r.out, "2147483648.00 pg/mL [capped]"));

    const auto v2 = (dir / "vault2.json").string();
    r = run_cli({"--vault", v2, "init", "--direction", "masculinizing", "--age", "30",
                 "--height-cm", "175.0", "--weight-kg", "80.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v2, "dose", "add", "--drug", "testosterone_cypionate_im",
                 "--mg", "1000", "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v2, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-02T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("0.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(r.out.find("30184.53 pg/mL") != std::string::npos);
    EXPECT_TRUE(r.out.find("43979.76 pg/mL") != std::string::npos);
    EXPECT_FALSE(r.out.find("0.00 pg/mL [capped]") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(cli_rejects_bad_input_without_writing) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "0",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "-1",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-02-30T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z", "--every", "7d"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z", "--every", "7d", "--count", "1"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z", "--every", "7d", "--count", "10001"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "dose", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("No doses recorded.") != std::string::npos);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2027-02-21T16:00:00Z", "--step", "1h"});
    EXPECT_EQ(r.exit_code, 3);
    EXPECT_FALSE(r.out.find("TIME (UTC)") != std::string::npos);
    r = run_cli({"unknown"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"help"});
    EXPECT_EQ(r.exit_code, 0);
    std::filesystem::remove_all(dir);
}

TEST(cli_remove_and_empty_vault) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-01T00:00:00Z", "--step", "1h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("0.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(r.out.find("Model estimate only. Not medical advice.") != std::string::npos);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "remove", "1"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("No doses recorded.") != std::string::npos);
    r = run_cli({"--vault", v, "dose", "remove", "99"});
    EXPECT_EQ(r.exit_code, 3);
    EXPECT_TRUE(r.err.find("dose not found") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(cli_forecast_overlays_modeled_labs_at_exact_times) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "testosterone", "--value", "550",
                 "--unit", "ng/dL", "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "100",
                 "--unit", "pg/mL", "--at", "2026-01-01T04:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "prolactin", "--value", "12",
                 "--unit", "ng/mL", "--at", "2026-01-01T04:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "50",
                 "--unit", "pg/mL", "--at", "2026-01-03T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-02T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Measured labs in range") != std::string::npos);
    EXPECT_TRUE(r.out.find("PRIOR MODEL (pg/mL)") != std::string::npos);
    EXPECT_TRUE(r.out.find("5500.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(r.out.find("100.00 pg/mL") != std::string::npos);
    EXPECT_TRUE(r.out.find("prolactin") == std::string::npos);
    EXPECT_TRUE(r.out.find("50.00 pg/mL") == std::string::npos);
    EXPECT_TRUE(r.out.find("2026-01-01T04:00:00Z") != std::string::npos);
    const std::string disclaimer =
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n";
    EXPECT_TRUE(r.out.ends_with(disclaimer));
    std::filesystem::remove_all(dir);
}

TEST(cli_forecast_without_labs_has_no_overlay) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-01T00:00:00Z", "--step", "1h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Measured labs in range") == std::string::npos);
    EXPECT_TRUE(r.out.find("TIME (UTC)") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(cli_drug_show_discloses_no_covariate_effect) {
    const auto r = run_cli({"drug", "show", "estradiol_oral"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("covariates: Age is used only by opt-in `forecast --pd` baseline; "
                           "height and weight are stored only.") != std::string::npos);
    EXPECT_TRUE(r.out.find("safety: ") != std::string::npos);
}

TEST(cli_issue_prints_github_url) {
    auto r = run_cli({"issue"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.out, "https://github.com/fantuanmtf/Transgender-HRT-Tracker-Desktop/issues\n");
    r = run_cli({"issue", "--bogus"});
    EXPECT_EQ(r.exit_code, 2);
}

#endif
