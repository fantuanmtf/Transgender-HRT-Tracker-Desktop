#if !defined(_WIN32)

#include <filesystem>
#include <string>
#include <unistd.h>

#include "integration/cli_runner.h"
#include "support/test.h"

using hrt_test::run_cli;

namespace {

std::filesystem::path make_temp_dir() {
    static int counter = 0;
    const auto dir = std::filesystem::temp_directory_path() /
                     ("hrt-pd-cli-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

}  // namespace

TEST(cli_forecast_pd_table_warnings_and_disclaimer) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "30",
                      "--height-cm", "170", "--weight-kg", "65"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-01T12:00:00Z", "--step", "12h", "--pd"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Warning: age baseline testosterone extrapolated outside 6.5-18.5 years.") !=
                std::string::npos);
    EXPECT_TRUE(r.out.find("SHBG (nmol/L)") != std::string::npos);
    EXPECT_TRUE(r.out.find("E2 FREE (pg/mL)") != std::string::npos);
    EXPECT_TRUE(r.out.find("T TOTAL (pg/mL)") != std::string::npos);
    EXPECT_TRUE(r.out.find("40.00 nmol/L") != std::string::npos);
    EXPECT_TRUE(r.out.find("PD notes: population rho=1") != std::string::npos);
    EXPECT_TRUE(r.out.ends_with(
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n"));
    std::filesystem::remove_all(dir);
}

TEST(cli_forecast_without_pd_stays_exogenous_only) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "30",
                      "--height-cm", "170", "--weight-kg", "65"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-01T12:00:00Z", "--step", "12h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("ESTRADIOL (pg/mL)") != std::string::npos);
    EXPECT_TRUE(r.out.find("TESTOSTERONE (pg/mL)") != std::string::npos);
    EXPECT_TRUE(r.out.find("SHBG (nmol/L)") == std::string::npos);
    EXPECT_TRUE(r.out.find("PD notes:") == std::string::npos);
    EXPECT_TRUE(r.out.ends_with(
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n"));
    std::filesystem::remove_all(dir);
}

TEST(cli_forecast_pd_uses_profile_baseline_and_gonadectomy) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "30",
                      "--height-cm", "170", "--weight-kg", "65"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "profile", "update", "--baseline-testosterone", "5000",
                 "--unit", "pg/mL", "--gonadectomy", "gonadectomy"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z",
                 "--to", "2026-01-01T12:00:00Z", "--step", "12h", "--pd"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Warning: age baseline testosterone extrapolated") ==
                std::string::npos);
    EXPECT_TRUE(r.out.find("200.00 pg/mL") != std::string::npos);
    std::filesystem::remove_all(dir);
}

#endif
