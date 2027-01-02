#include "hrt/model/profile.h"
#include "support/test.h"

TEST(profile_defaults_and_gonadectomy_parse) {
    hrt::Profile p{};
    EXPECT_EQ(p.gonadectomy, hrt::Gonadectomy::none);
    EXPECT_EQ(p.baseline_testosterone_pg_ml, 0);
    EXPECT_TRUE(hrt::parse_gonadectomy("none").ok());
    EXPECT_TRUE(hrt::parse_gonadectomy("hysterectomy_only").ok());
    EXPECT_TRUE(hrt::parse_gonadectomy("gonadectomy").ok());
    EXPECT_EQ(hrt::to_string(hrt::Gonadectomy::hysterectomy_only), "hysterectomy_only");
    EXPECT_EQ(hrt::parse_gonadectomy("bso").error().code, hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_gonadectomy("None").error().code, hrt::ErrorCode::invalid_argument);
}

TEST(profile_validation_checks_physiology_fields) {
    hrt::Profile good{hrt::Direction::feminizing, 28, 1700, 65000,
                      hrt::Gonadectomy::gonadectomy, 12345};
    EXPECT_TRUE(hrt::validate_profile(good).ok());
    hrt::Profile bad = good;
    bad.baseline_testosterone_pg_ml = -1;
    EXPECT_FALSE(hrt::validate_profile(bad).ok());
    bad.baseline_testosterone_pg_ml = hrt::kPgMlSaturatedHundredths;
    EXPECT_EQ(hrt::validate_profile(bad).error().code, hrt::ErrorCode::out_of_range);
    bad.baseline_testosterone_pg_ml = hrt::kPgMlSaturatedHundredths - 1;
    EXPECT_TRUE(hrt::validate_profile(bad).ok());
    bad = good;
    bad.gonadectomy = static_cast<hrt::Gonadectomy>(99);
    EXPECT_FALSE(hrt::validate_profile(bad).ok());
}
