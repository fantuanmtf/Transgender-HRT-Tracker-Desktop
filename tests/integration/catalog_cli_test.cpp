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
                     ("hrt-catalog-cli-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

}  // namespace

TEST(cli_catalog_gel_units_and_tracked_only_display) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);

    r = run_cli({"--vault", v, "drug", "show", "estradiol_gel_006"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("status: tracked-only") != std::string::npos);
    EXPECT_TRUE(r.out.find("600 ug hormone per gram") != std::string::npos);
    EXPECT_TRUE(r.out.find("tracked-only reason:") != std::string::npos);

    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_gel_006", "--gel-grams",
                 "1.25", "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("0.75 mg (1.25 g gel)") != std::string::npos);

    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_gel_006", "--gel-grams",
                 "2.5", "--at", "2026-01-01T12:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("1.5 mg (2.5 g gel)") != std::string::npos);

    r = run_cli({"--vault", v, "dose", "list"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("0.75 mg (1.25 g gel)") != std::string::npos);
    EXPECT_TRUE(r.out.find("1.5 mg (2.5 g gel)") != std::string::npos);

    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_gel_006", "--mg", "1",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 2);
    EXPECT_TRUE(r.err.find("gel-grams") != std::string::npos);

    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--gel-grams", "1",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 2);
    EXPECT_TRUE(r.err.find("--mg") != std::string::npos);

    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_gel_006", "--gel-grams",
                 "0.001", "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 3);
    EXPECT_TRUE(r.err.find("whole number of micrograms") != std::string::npos);

    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z", "--to",
                 "2026-01-02T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Tracked-only drugs not modeled in this forecast: "
                           "estradiol_gel_006.") != std::string::npos);
    EXPECT_TRUE(r.out.find("Model estimate only. Not medical advice. Do not change your "
                           "prescribed dose based on this output.") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(cli_forecast_skips_tracked_only_without_hiding_forecasted_doses) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                 "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "spironolactone_oral", "--mg", "50",
                 "--at", "2026-01-01T06:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "dose", "add", "--drug", "bicalutamide_oral", "--mg", "25",
                 "--at", "2026-03-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);

    r = run_cli({"--vault", v, "forecast", "--from", "2026-01-01T00:00:00Z", "--to",
                 "2026-01-02T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Tracked-only drugs not modeled in this forecast: "
                           "spironolactone_oral.") != std::string::npos);
    EXPECT_TRUE(r.out.find("bicalutamide_oral") == std::string::npos);
    EXPECT_TRUE(r.out.find("64.09 pg/mL") != std::string::npos);
    std::filesystem::remove_all(dir);
}

#endif
