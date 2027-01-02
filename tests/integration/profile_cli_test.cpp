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
                     ("hrt-profile-test-" + std::to_string(::getpid()) + "-" +
                      std::to_string(++counter));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

}  // namespace

TEST(profile_show_defaults_and_update_fields) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "feminizing", "--age", "28",
                      "--height-cm", "170", "--weight-kg", "65"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "profile", "show"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Gonadectomy: none") != std::string::npos);
    EXPECT_TRUE(r.out.find("Baseline testosterone: not set") != std::string::npos);

    r = run_cli({"--vault", v, "profile", "update", "--gonadectomy", "gonadectomy"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Updated profile.") != std::string::npos);
    EXPECT_TRUE(r.out.find("Gonadectomy: gonadectomy") != std::string::npos);

    r = run_cli({"--vault", v, "profile", "update", "--baseline-testosterone", "550",
                 "--unit", "ng/dL"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Baseline testosterone: 5500.00 pg/mL") != std::string::npos);
    r = run_cli({"--vault", v, "profile", "show"});
    EXPECT_TRUE(r.out.find("Gonadectomy: gonadectomy") != std::string::npos);
    EXPECT_TRUE(r.out.find("Baseline testosterone: 5500.00 pg/mL") != std::string::npos);

    r = run_cli({"--vault", v, "profile", "update", "--baseline-testosterone", "0",
                 "--unit", "pg/mL"});
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_TRUE(r.out.find("Baseline testosterone: not set") != std::string::npos);
    r = run_cli({"--vault", v, "profile", "show"});
    EXPECT_TRUE(r.out.find("Baseline testosterone: not set") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST(profile_update_validates_options) {
    const auto dir = make_temp_dir();
    const auto v = (dir / "vault.json").string();
    auto r = run_cli({"--vault", v, "init", "--direction", "masculinizing", "--age", "30",
                      "--height-cm", "175", "--weight-kg", "80"});
    EXPECT_EQ(r.exit_code, 0);
    r = run_cli({"--vault", v, "profile", "update"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "profile", "update", "--gonadectomy", "bso"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "profile", "update", "--baseline-testosterone", "500"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "profile", "update", "--unit", "ng/dL"});
    EXPECT_EQ(r.exit_code, 2);
    r = run_cli({"--vault", v, "profile", "update", "--baseline-testosterone", "1",
                 "--unit", "mg/dL"});
    EXPECT_EQ(r.exit_code, 3);
    r = run_cli({"--vault", v, "profile", "show"});
    EXPECT_TRUE(r.out.find("Gonadectomy: none") != std::string::npos);
    std::filesystem::remove_all(dir);
}

#endif
