#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include "hrt/base/decimal_format.h"
#include "hrt/base/pgml.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/dose_event.h"
#include "hrt/pk/analyte_predictor.h"
#include "integration/cli_runner.h"
#include "support/test.h"

using hrt_test::run_cli;
using hrt_test::run_cli_with_input;

namespace {

#if !defined(_WIN32)

std::string make_temp_dir() {
    static int counter = 0;
    const auto path = std::filesystem::temp_directory_path() /
                      ("hrt-inference-cli-test-" + std::to_string(::getpid()) + "-" +
                       std::to_string(++counter));
    std::filesystem::create_directories(path);
    return path.string();
}

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void init_plain(const std::string& vault) {
    auto r = run_cli({"--vault", vault, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170.0", "--weight-kg", "65.000"});
    ASSERT_EQ(r.exit_code, 0);
}

std::vector<std::pair<hrt::Instant, std::int64_t>> estradiol_labs(const hrt::Instant start) {
    const std::vector<hrt::DoseEvent> doses{hrt::DoseEvent{1, "estradiol_oral", 2000, start}};
    const auto resolved = hrt::resolve_doses(
        std::span<const hrt::DoseEvent>(doses), hrt::all_drugs());
    EXPECT_TRUE(resolved.ok());
    const hrt::Fp s_scale = hrt::Fp::from_ratio(6, 5);
    const hrt::Fp k_scale = hrt::Fp::from_ratio(11, 10);
    std::vector<std::pair<hrt::Instant, std::int64_t>> out;
    for (std::int64_t h = 12; h <= 120; h += 12) {
        const hrt::Instant at{start.seconds + h * 3600};
        const auto level = hrt::predict_analyte_level(
            resolved.value(), hrt::Analyte::estradiol, at, s_scale, k_scale);
        EXPECT_TRUE(level.ok());
        const auto pg = hrt::pgml_from_fp(level.value().level, level.value().saturated);
        out.emplace_back(at, pg.hundredths);
    }
    return out;
}

void add_estradiol_labs(const std::string& vault,
                        const std::vector<std::pair<hrt::Instant, std::int64_t>>& labs) {
    for (const auto& [at, hundredths] : labs) {
        auto r = run_cli({"--vault", vault, "lab", "add", "--analyte", "estradiol",
                          "--value", hrt::format_scaled_decimal(hundredths, 2), "--unit",
                          "pg/mL", "--at", hrt::format_instant(at)});
        ASSERT_EQ(r.exit_code, 0);
    }
}

TEST(inference_cli_method_errors_list_six_and_reject_pd_for_fixed) {
    const std::string dir = make_temp_dir();
    const std::string vault = dir + "/vault.json";
    init_plain(vault);
    auto missing = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                            "--from", "2026-01-01T00:00:00Z", "--to",
                            "2026-01-02T00:00:00Z", "--step", "1d"});
    EXPECT_EQ(missing.exit_code, 2);
    EXPECT_TRUE(missing.err.find("hybrid-mipd") != std::string::npos);
    EXPECT_TRUE(missing.err.find("ekf") != std::string::npos);
    EXPECT_TRUE(missing.err.find("ou-kalman") != std::string::npos);
    EXPECT_TRUE(missing.err.find("full-bayes") != std::string::npos);
    auto unknown = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                            "--method", "nope", "--from", "2026-01-01T00:00:00Z",
                            "--to", "2026-01-02T00:00:00Z", "--step", "1d"});
    EXPECT_EQ(unknown.exit_code, 2);
    EXPECT_TRUE(unknown.err.find("exposure") != std::string::npos);
    auto pd_fixed = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                             "--method", "exposure", "--from", "2026-01-01T00:00:00Z",
                             "--to", "2026-01-02T00:00:00Z", "--step", "1d", "--pd"});
    EXPECT_EQ(pd_fixed.exit_code, 2);
    EXPECT_TRUE(pd_fixed.err.find("--pd is not supported by method exposure") !=
                std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(inference_cli_four_methods_accept_and_are_read_only_deterministic) {
    const std::string dir = make_temp_dir();
    const std::string vault = dir + "/vault.json";
    init_plain(vault);
    const hrt::Instant start{1767225600};
    auto dose = run_cli({"--vault", vault, "dose", "add", "--drug", "estradiol_oral",
                         "--mg", "2", "--at", hrt::format_instant(start)});
    ASSERT_EQ(dose.exit_code, 0);
    add_estradiol_labs(vault, estradiol_labs(start));
    const std::string before = read_file(vault);
    for (const char* method : {"hybrid-mipd", "ekf", "ou-kalman", "full-bayes"}) {
        const std::string to = hrt::format_instant(hrt::Instant{start.seconds + 7 * 86400});
        auto r1 = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                           "--method", method, "--from", hrt::format_instant(start),
                           "--to", to, "--step", "1d"});
        ASSERT_EQ(r1.exit_code, 0);
        EXPECT_TRUE(r1.out.find(std::string("Calibration: estradiol using ") + method) != std::string::npos);
        EXPECT_TRUE(r1.out.find("Model: standard") != std::string::npos);
        EXPECT_TRUE(r1.out.find("Assumptions:") != std::string::npos);
        const std::string disclaimer =
            "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.";
        EXPECT_TRUE(r1.out.find(disclaimer) != std::string::npos);
        EXPECT_TRUE(r1.out.rfind(disclaimer + "\n") != std::string::npos);
        EXPECT_TRUE(r1.out.find("Data quality:") != std::string::npos);
        auto r2 = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                           "--method", method, "--from", hrt::format_instant(start),
                           "--to", to, "--step", "1d"});
        ASSERT_EQ(r2.exit_code, 0);
        EXPECT_EQ(r1.out, r2.out);
        EXPECT_EQ(read_file(vault), before);
    }
    std::filesystem::remove_all(dir);
}

TEST(inference_cli_refusal_exits_zero_and_pd_reports_model) {
    const std::string dir = make_temp_dir();
    const std::string vault = dir + "/vault.json";
    init_plain(vault);
    const hrt::Instant start{1767225600};
    auto dose = run_cli({"--vault", vault, "dose", "add", "--drug", "estradiol_oral",
                         "--mg", "2", "--at", hrt::format_instant(start)});
    ASSERT_EQ(dose.exit_code, 0);
    auto one = run_cli({"--vault", vault, "lab", "add", "--analyte", "estradiol",
                        "--value", "100.00", "--unit", "pg/mL", "--at",
                        hrt::format_instant(hrt::Instant{start.seconds + 43200})});
    ASSERT_EQ(one.exit_code, 0);
    auto r = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                      "--method", "hybrid-mipd", "--from", hrt::format_instant(start),
                      "--to", hrt::format_instant(hrt::Instant{start.seconds + 86400}),
                      "--step", "6h"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Calibration refused:") != std::string::npos);
    EXPECT_TRUE(r.out.find("requires at least 3 usable labs") != std::string::npos);
    auto pd = run_cli({"--vault", vault, "calibrate", "--analyte", "estradiol",
                       "--method", "full-bayes", "--from", hrt::format_instant(start),
                       "--to", hrt::format_instant(hrt::Instant{start.seconds + 86400}),
                       "--step", "6h", "--pd"});
    EXPECT_EQ(pd.exit_code, 0);
    EXPECT_TRUE(pd.out.find("Model: pd") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(inference_cli_full_bayes_pd_testosterone_reports_caveats) {
    const std::string dir = make_temp_dir();
    const std::string vault = dir + "/vault.json";
    init_plain(vault);
    const hrt::Instant start{1767225600};
    auto dose = run_cli({"--vault", vault, "dose", "add", "--drug", "testosterone_cypionate_im",
                         "--mg", "200", "--at", hrt::format_instant(start)});
    ASSERT_EQ(dose.exit_code, 0);
    for (int day : {2, 5, 9, 14}) {
        auto lab = run_cli({"--vault", vault, "lab", "add", "--analyte", "testosterone",
                            "--value", "300.00", "--unit", "pg/mL", "--at",
                            hrt::format_instant(hrt::Instant{start.seconds + day * 86400})});
        ASSERT_EQ(lab.exit_code, 0);
    }
    const std::string before = read_file(vault);
    auto r = run_cli({"--vault", vault, "calibrate", "--analyte", "testosterone",
                      "--method", "full-bayes", "--from", hrt::format_instant(start),
                      "--to", hrt::format_instant(hrt::Instant{start.seconds + 16 * 86400}),
                      "--step", "1d", "--pd"});
    ASSERT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Model: pd") != std::string::npos);
    EXPECT_TRUE(r.out.find("not a diagnosis") != std::string::npos);
    EXPECT_TRUE(r.out.find("no antiandrogen exposure before usable labs") != std::string::npos);
    const std::string disclaimer =
        "Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.";
    EXPECT_TRUE(r.out.rfind(disclaimer + "\n") != std::string::npos);
    EXPECT_EQ(read_file(vault), before);
    std::filesystem::remove_all(dir);
}

TEST(inference_cli_pd_non_full_bayes_discloses_latents_and_tracked_only) {
    const std::string dir = make_temp_dir();
    const std::string vault = dir + "/vault.json";
    init_plain(vault);
    const hrt::Instant start{1767225600};
    auto gel = run_cli({"--vault", vault, "dose", "add", "--drug", "testosterone_gel_1pct",
                        "--gel-grams", "0.1", "--at", hrt::format_instant(start)});
    ASSERT_EQ(gel.exit_code, 0);
    for (int day : {2, 5, 9, 14}) {
        auto lab = run_cli({"--vault", vault, "lab", "add", "--analyte", "testosterone",
                            "--value", "300.00", "--unit", "pg/mL", "--at",
                            hrt::format_instant(hrt::Instant{start.seconds + day * 86400})});
        ASSERT_EQ(lab.exit_code, 0);
    }
    const std::string before = read_file(vault);
    auto r = run_cli({"--vault", vault, "calibrate", "--analyte", "testosterone",
                      "--method", "ekf", "--from", hrt::format_instant(start),
                      "--to", hrt::format_instant(hrt::Instant{start.seconds + 16 * 86400}),
                      "--step", "1d", "--pd"});
    ASSERT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Model: pd") != std::string::npos);
    EXPECT_TRUE(r.out.find("PD latent factors are not fitted by this method; rho=1.0 and aa=1.0.") !=
                std::string::npos);
    EXPECT_TRUE(r.out.find("Tracked-only doses not modeled in this calibration: "
                           "testosterone_gel_1pct.") != std::string::npos);
    EXPECT_EQ(read_file(vault), before);
    std::filesystem::remove_all(dir);
}

#endif

}  // namespace
