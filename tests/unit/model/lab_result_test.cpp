#include "hrt/model/lab_result.h"
#include "support/test.h"

TEST(analyte_names_and_parse) {
    EXPECT_EQ(hrt::to_string(hrt::Analyte::progesterone), "progesterone");
    EXPECT_EQ(hrt::to_string(hrt::Analyte::prolactin), "prolactin");
    EXPECT_EQ(hrt::to_string(hrt::Analyte::lh), "lh");
    EXPECT_EQ(hrt::to_string(hrt::Analyte::fsh), "fsh");
    EXPECT_TRUE(hrt::parse_analyte("testosterone").ok());
    EXPECT_EQ(hrt::parse_analyte("Testosterone").error().code, hrt::ErrorCode::invalid_argument);
    EXPECT_TRUE(hrt::is_modeled_analyte(hrt::Analyte::estradiol));
    EXPECT_TRUE(hrt::is_modeled_analyte(hrt::Analyte::testosterone));
    EXPECT_FALSE(hrt::is_modeled_analyte(hrt::Analyte::prolactin));
}

TEST(lab_units_convert_exactly) {
    const auto t_ngdl = hrt::parse_lab_value(hrt::Analyte::testosterone, "550", "ng/dL");
    ASSERT_TRUE(t_ngdl.ok());
    EXPECT_EQ(t_ngdl.value(), 550000);
    EXPECT_EQ(hrt::format_lab_value(hrt::LabResult{1, hrt::Analyte::testosterone,
                                                   t_ngdl.value(), "pg/mL",
                                                   hrt::Instant{1767225600}}),
              "5500.00 pg/mL");
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::testosterone, "550.123", "ng/dL").value(), 550123);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::testosterone, "1.23456", "ng/mL").value(), 123456);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::testosterone, "123.45", "pg/mL").value(), 12345);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::estradiol, "123.45", "pg/mL").value(), 12345);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::prolactin, "12.34", "ng/mL").value(), 1234);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::lh, "5.6", "mIU/mL").value(), 560);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::estradiol, "0", "pg/mL").value(), 0);
    EXPECT_TRUE(hrt::parse_lab_value(hrt::Analyte::estradiol, "1.2300", "pg/mL").ok());
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::testosterone, "550", "NG/DL").value(), 550000);
}

TEST(lab_units_reject_bad_input) {
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::estradiol, "123.456", "pg/mL").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::testosterone, "550.1234", "ng/dL").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::estradiol, "12", "ng/dL").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::progesterone, "1.0", "pg/mL").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::estradiol, "2147483648.00", "pg/mL").error().code,
              hrt::ErrorCode::out_of_range);
    EXPECT_TRUE(hrt::parse_lab_value(hrt::Analyte::estradiol, "2147483647.99", "pg/mL").ok());
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::estradiol, "-1", "pg/mL").error().code,
              hrt::ErrorCode::invalid_argument);
}

TEST(lab_validation_uses_canonical_unit) {
    const hrt::LabResult good{1, hrt::Analyte::testosterone, 550000, "pg/mL", hrt::Instant{0}};
    EXPECT_TRUE(hrt::validate_lab_result(good).ok());
    EXPECT_FALSE(hrt::validate_lab_result(hrt::LabResult{0, hrt::Analyte::estradiol, 100, "pg/mL", hrt::Instant{0}}).ok());
    EXPECT_FALSE(hrt::validate_lab_result(hrt::LabResult{1, hrt::Analyte::testosterone, 100, "ng/dL", hrt::Instant{0}}).ok());
    EXPECT_FALSE(hrt::validate_lab_result(hrt::LabResult{1, hrt::Analyte::estradiol, -1, "pg/mL", hrt::Instant{0}}).ok());
    EXPECT_FALSE(hrt::validate_lab_result(hrt::LabResult{1, hrt::Analyte::estradiol, 1, "pg/mL", hrt::Instant{-1}}).ok());
    EXPECT_EQ(hrt::canonical_lab_unit(hrt::Analyte::lh), "mIU/mL");
}

TEST(shbg_and_albumin_units_convert_exactly) {
    EXPECT_EQ(hrt::to_string(hrt::Analyte::shbg), "shbg");
    EXPECT_EQ(hrt::to_string(hrt::Analyte::albumin), "albumin");
    EXPECT_TRUE(hrt::parse_analyte("shbg").ok());
    EXPECT_TRUE(hrt::parse_analyte("albumin").ok());
    EXPECT_FALSE(hrt::is_modeled_analyte(hrt::Analyte::shbg));
    EXPECT_FALSE(hrt::is_modeled_analyte(hrt::Analyte::albumin));
    EXPECT_EQ(hrt::canonical_lab_unit(hrt::Analyte::shbg), "nmol/L");
    EXPECT_EQ(hrt::canonical_lab_unit(hrt::Analyte::albumin), "g/dL");
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::shbg, "41.25", "nmol/L").value(), 4125);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::shbg, "41", "NMOL/L").value(), 4100);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "4.3", "g/dL").value(), 430);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "4.30", "G/DL").value(), 430);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "43.00", "g/L").value(), 430);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "43.0", "g/L").value(), 430);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::shbg, "100.5", "nmol/L").value(), 10050);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::shbg, "100.555", "nmol/L").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "43.01", "g/L").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "4.301", "g/dL").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::shbg, "1", "pg/mL").error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::parse_lab_value(hrt::Analyte::albumin, "-1", "g/dL").error().code,
              hrt::ErrorCode::invalid_argument);
}
