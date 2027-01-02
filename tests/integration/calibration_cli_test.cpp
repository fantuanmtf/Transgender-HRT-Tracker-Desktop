#if !defined(_WIN32)

#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <unistd.h>
#include <vector>

#include "hrt/base/decimal_format.h"
#include "hrt/base/pgml.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/fit/grid.h"
#include "hrt/model/dose_event.h"
#include "hrt/pk/analyte_predictor.h"
#include "integration/cli_runner.h"
#include "support/test.h"

using hrt_test::run_cli;
using hrt_test::run_cli_with_input;

namespace {

std::filesystem::path make_temp_dir() {
    static int counter = 0;
    const auto dir = std::filesystem::temp_directory_path() /
                     ("hrt-calibration-cli-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
}

void init_plain(const std::string& vault) {
    const auto r = run_cli({"--vault", vault, "init", "--direction", "feminizing", "--age", "28",
                            "--height-cm", "170.0", "--weight-kg", "65.000"});
    EXPECT_EQ(r.exit_code, 0);
}

std::string pgml_text(std::int64_t hundredths) {
    return hrt::format_scaled_decimal(hundredths, 2);
}

std::vector<hrt::DoseEvent> estradiol_doses(hrt::Instant start) {
    std::vector<hrt::DoseEvent> doses;
    for (int day = 0; day < 5; ++day) {
        doses.push_back(hrt::DoseEvent{static_cast<std::uint64_t>(day + 1), "estradiol_oral",
                                       2000,
                                       hrt::Instant{start.seconds + static_cast<std::int64_t>(day) * 86400}});
    }
    return doses;
}

std::vector<std::pair<hrt::Instant, std::int64_t>> estradiol_labs(hrt::Instant start) {
    std::vector<hrt::DoseEvent> doses = estradiol_doses(start);
    const auto resolved =
        hrt::resolve_doses(std::span<const hrt::DoseEvent>(doses), hrt::all_drugs()).value();
    const hrt::Fp scale = hrt::factor_from_log2(hrt::Fp::from_ratio(-1, 2));
    std::vector<std::pair<hrt::Instant, std::int64_t>> labs;
    for (int i = 0; i <= 12; ++i) {
        const hrt::Instant at{start.seconds + (48 + i * 4) * 3600};
        const auto predicted =
            hrt::predict_analyte_level(resolved, hrt::Analyte::estradiol, at, scale).value();
        const hrt::PgMl value = hrt::pgml_from_fp(predicted.level, predicted.saturated);
        labs.emplace_back(at, value.hundredths);
    }
    return labs;
}

std::vector<std::pair<hrt::Instant, std::int64_t>> testosterone_labs(hrt::Instant start) {
    const std::vector<hrt::DoseEvent> doses{hrt::DoseEvent{
        1, "testosterone_cypionate_im", 200000, start}};
    const auto resolved =
        hrt::resolve_doses(std::span<const hrt::DoseEvent>(doses), hrt::all_drugs()).value();
    const hrt::Fp s_scale = hrt::factor_from_log2(hrt::Fp::from_ratio(1, 4));
    const hrt::Fp k_scale = hrt::factor_from_log2(hrt::Fp::from_ratio(-1, 4));
    std::vector<std::pair<hrt::Instant, std::int64_t>> labs;
    for (int days : {2, 5, 9, 14}) {
        const hrt::Instant at{start.seconds + static_cast<std::int64_t>(days) * 86400};
        const auto predicted = hrt::predict_analyte_level(
                                   resolved, hrt::Analyte::testosterone, at, s_scale, k_scale)
                                   .value();
        const hrt::PgMl value = hrt::pgml_from_fp(predicted.level, predicted.saturated);
        labs.emplace_back(at, value.hundredths);
    }
    return labs;
}

}  // namespace

TEST(calibrate_requires_explicit_known_method) {
    auto missing = run_cli({"calibrate", "--analyte", "estradiol",
                            "--from", "2026-01-01T00:00:00Z",
                            "--to", "2026-01-02T00:00:00Z", "--step", "1d"});
    EXPECT_EQ(missing.exit_code, 2);
    EXPECT_TRUE(missing.err.find("exposure") != std::string::npos);
    EXPECT_TRUE(missing.err.find("exposure-ke") != std::string::npos);
    auto unknown = run_cli({"calibrate", "--analyte", "estradiol", "--method", "auto",
                            "--from", "2026-01-01T00:00:00Z",
                            "--to", "2026-01-02T00:00:00Z", "--step", "1d"});
    EXPECT_EQ(unknown.exit_code, 2);
    EXPECT_TRUE(unknown.err.find("exposure") != std::string::npos);
    EXPECT_TRUE(unknown.err.find("exposure-ke") != std::string::npos);
}

TEST(calibration_refusal_shows_prior_and_measurements_exit_zero) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    init_plain(v);
    auto r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                      "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "50",
                 "--unit", "pg/mL", "--at", "2025-12-31T23:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value", "100",
                 "--unit", "pg/mL", "--at", "2026-01-01T06:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "calibrate", "--analyte", "estradiol", "--method", "exposure",
                 "--from", "2026-01-01T00:00:00Z", "--to", "2026-01-02T00:00:00Z", "--step",
                 "1d"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Calibration refused:") != std::string::npos);
    EXPECT_TRUE(r.out.find("requires at least 2 usable labs; found 1") != std::string::npos);
    EXPECT_TRUE(r.out.find("PRIOR (pg/mL)") != std::string::npos);
    EXPECT_TRUE(r.out.find("excluded: no modeled concentration from recorded doses at collection time") !=
                std::string::npos);
    EXPECT_TRUE(r.out.find("CALIBRATED (pg/mL)") == std::string::npos);
    EXPECT_TRUE(r.out.ends_with(
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n"));
    std::filesystem::remove_all(dir);
}

TEST(calibrate_rejects_non_modeled_analyte) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    init_plain(v);
    const auto r = run_cli({"--vault", v, "calibrate", "--analyte", "prolactin", "--method",
                            "exposure", "--from", "2026-01-01T00:00:00Z",
                            "--to", "2026-01-02T00:00:00Z", "--step", "1d"});
    EXPECT_NE(r.exit_code, 0);
    EXPECT_TRUE(r.err.find("calibration model") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(calibration_exposure_cli_accepts_read_only_and_deterministic) {
    const auto dir = make_temp_dir();
    const auto path = dir / "vault.json";
    const auto v = path.string();
    init_plain(v);
    const auto start = hrt::parse_instant("2026-01-01T00:00:00Z").value();
    for (int day = 0; day < 5; ++day) {
        const auto at = hrt::format_instant(
            hrt::Instant{start.seconds + static_cast<std::int64_t>(day) * 86400});
        auto r = run_cli({"--vault", v, "dose", "add", "--drug", "estradiol_oral", "--mg", "2",
                          "--at", at});
        EXPECT_EQ(r.exit_code, 0);
    }
    for (const auto& [at, hundredths] : estradiol_labs(start)) {
        auto r = run_cli({"--vault", v, "lab", "add", "--analyte", "estradiol", "--value",
                          pgml_text(hundredths), "--unit", "pg/mL", "--at",
                          hrt::format_instant(at)});
        EXPECT_EQ(r.exit_code, 0);
    }
    const std::string before = read_file(path);
    const auto first = run_cli({"--vault", v, "calibrate", "--analyte", "estradiol", "--method",
                                "exposure", "--from", "2026-01-01T00:00:00Z", "--to",
                                "2026-01-05T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(first.exit_code, 0);
    EXPECT_TRUE(first.out.find("Calibration: estradiol using exposure") != std::string::npos);
    EXPECT_TRUE(first.out.find("Assumptions:") != std::string::npos);
    EXPECT_TRUE(first.out.find("Fit accepted: s = ") != std::string::npos);
    EXPECT_TRUE(first.out.find("90% interval [") != std::string::npos);
    EXPECT_TRUE(first.out.find("PRIOR (pg/mL)") != std::string::npos);
    EXPECT_TRUE(first.out.find("CALIBRATED (pg/mL)") != std::string::npos);
    EXPECT_TRUE(first.out.find("Data quality: used 13 lab(s), excluded 0 lab(s), ignored 0 lab(s) after --to.") !=
                std::string::npos);
    EXPECT_TRUE(first.out.find("does not change recorded doses or lab values") != std::string::npos);
    EXPECT_TRUE(first.out.find("increase") == std::string::npos);
    EXPECT_TRUE(first.out.find("decrease") == std::string::npos);
    EXPECT_TRUE(first.out.ends_with(
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n"));
    EXPECT_EQ(read_file(path), before);

    const auto second = run_cli({"--vault", v, "calibrate", "--analyte", "estradiol", "--method",
                                 "exposure", "--from", "2026-01-01T00:00:00Z", "--to",
                                 "2026-01-05T00:00:00Z", "--step", "12h"});
    EXPECT_EQ(second.exit_code, 0);
    EXPECT_EQ(second.out, first.out);
    EXPECT_EQ(read_file(path), before);
    std::filesystem::remove_all(dir);
}

TEST(calibration_exposure_ke_cli_accepts_both_factors) {
    const auto dir = make_temp_dir();
    const auto path = dir / "vault.json";
    const auto v = path.string();
    init_plain(v);
    const auto start = hrt::parse_instant("2026-01-01T00:00:00Z").value();
    auto r = run_cli({"--vault", v, "dose", "add", "--drug", "testosterone_cypionate_im",
                      "--mg", "200", "--at", "2026-01-01T00:00:00Z"});
    EXPECT_EQ(r.exit_code, 0);
    for (const auto& [at, hundredths] : testosterone_labs(start)) {
        r = run_cli({"--vault", v, "lab", "add", "--analyte", "testosterone", "--value",
                     pgml_text(hundredths), "--unit", "pg/mL", "--at",
                     hrt::format_instant(at)});
        EXPECT_EQ(r.exit_code, 0);
    }
    const std::string before = read_file(path);
    const auto run = run_cli({"--vault", v, "calibrate", "--analyte", "testosterone", "--method",
                              "exposure-ke", "--from", "2026-01-01T00:00:00Z", "--to",
                              "2026-01-16T00:00:00Z", "--step", "1d"});
    EXPECT_EQ(run.exit_code, 0);
    EXPECT_TRUE(run.out.find("Calibration: testosterone using exposure-ke") != std::string::npos);
    EXPECT_TRUE(run.out.find("Fit accepted: s = ") != std::string::npos);
    EXPECT_TRUE(run.out.find("Fit accepted: k = ") != std::string::npos);
    EXPECT_TRUE(run.out.find("marginal, not joint") != std::string::npos);
    EXPECT_TRUE(run.out.find("PRIOR (pg/mL)") != std::string::npos);
    EXPECT_TRUE(run.out.find("CALIBRATED (pg/mL)") != std::string::npos);
    EXPECT_TRUE(run.out.ends_with(
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n"));
    EXPECT_EQ(read_file(path), before);
    std::filesystem::remove_all(dir);
}

TEST(calibration_sealed_own_read_only_accepted_and_refused) {
    const auto dir = make_temp_dir();
    const auto path = dir / "vault.json";
    const auto v = path.string();
    const std::string password = "correct horse battery staple";
    const std::string duress = "duress code 9876";
    auto r = run_cli_with_input(
        {"--vault", v, "key", "init", "--direction", "masculinizing", "--age", "30",
         "--height-cm", "175.0", "--weight-kg", "80.000"},
        "1\n" + password + "\n" + password + "\n" + duress + "\n" + duress + "\n");
    EXPECT_EQ(r.exit_code, 0);
    const auto start = hrt::parse_instant("2026-01-01T00:00:00Z").value();
    r = run_cli_with_input(
        {"--vault", v, "dose", "add", "--drug", "testosterone_cypionate_im", "--mg", "200",
         "--at", "2026-01-01T00:00:00Z"},
        password + "\n");
    EXPECT_EQ(r.exit_code, 0);
    for (const auto& [at, hundredths] : testosterone_labs(start)) {
        r = run_cli_with_input(
            {"--vault", v, "lab", "add", "--analyte", "testosterone", "--value",
             pgml_text(hundredths), "--unit", "pg/mL", "--at", hrt::format_instant(at)},
            password + "\n");
        EXPECT_EQ(r.exit_code, 0);
    }
    const std::string before = read_file(path);
    const auto accepted = run_cli_with_input(
        {"--vault", v, "calibrate", "--analyte", "testosterone", "--method", "exposure-ke",
         "--from", "2026-01-01T00:00:00Z", "--to", "2026-01-16T00:00:00Z", "--step", "1d"},
        password + "\n");
    EXPECT_EQ(accepted.exit_code, 0);
    EXPECT_TRUE(accepted.out.find("Fit accepted: s = ") != std::string::npos);
    EXPECT_TRUE(accepted.out.find("Fit accepted: k = ") != std::string::npos);
    EXPECT_TRUE(accepted.out.find(password) == std::string::npos);
    EXPECT_EQ(read_file(path), before);

    const auto refused = run_cli_with_input(
        {"--vault", v, "calibrate", "--analyte", "estradiol", "--method", "exposure",
         "--from", "2026-01-01T00:00:00Z", "--to", "2026-01-02T00:00:00Z", "--step", "1d"},
        password + "\n");
    EXPECT_EQ(refused.exit_code, 0);
    EXPECT_TRUE(refused.out.find("Calibration refused:") != std::string::npos);
    EXPECT_TRUE(refused.out.find("CALIBRATED (pg/mL)") == std::string::npos);
    EXPECT_TRUE(refused.out.ends_with(
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.\n"));
    EXPECT_EQ(read_file(path), before);
    std::filesystem::remove_all(dir);
}

#endif
