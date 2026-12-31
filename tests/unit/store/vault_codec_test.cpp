#include <limits>

#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"
#include "support/test.h"

TEST(vault_roundtrip_and_schema) {
    hrt::Vault v{hrt::Profile{hrt::Direction::feminizing, 28, 1700, 65000},
                 {hrt::DoseEvent{1, "estradiol_oral", 2000, hrt::Instant{1767225600}}}, {}};
    const std::string text = hrt::encode_vault(v).value();
    EXPECT_TRUE(text.find('.') == std::string::npos);
    EXPECT_EQ(text,
              "{\"schema\":4,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
              "\"height_mm\":1700,\"weight_g\":65000,\"gonadectomy\":\"none\","
              "\"baseline_testosterone_pg_ml\":0},\"doses\":[{\"id\":1,"
              "\"drug\":\"estradiol_oral\",\"dose_ug\":2000,\"at\":1767225600}],\"labs\":[],"
              "\"journal\":[]}");
    const hrt::Vault back = hrt::decode_vault(text).value();
    EXPECT_EQ(back.profile.age_years, 28);
    EXPECT_EQ(back.doses.size(), 1U);
    EXPECT_EQ(back.doses[0].dose_ug, 2000);
    EXPECT_TRUE(back == v);
    EXPECT_FALSE(hrt::decode_vault("{\"schema\":2,\"profile\":{},\"doses\":[]}").ok());
    EXPECT_FALSE(hrt::decode_vault(
                     "{\"schema\":1,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
                     "\"height_mm\":1700,\"weight_g\":65000},\"doses\":[{\"id\":1,"
                     "\"drug\":\"estradiol_oral\",\"dose_ug\":1.5,\"at\":0}]}")
                     .ok());
    EXPECT_FALSE(hrt::decode_vault(
                     "{\"schema\":1,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
                     "\"height_mm\":1700,\"weight_g\":65000},\"doses\":[{\"id\":1,"
                     "\"drug\":\"estradiol_oral\",\"dose_ug\":1,\"at\":0},{\"id\":1,"
                     "\"drug\":\"estradiol_oral\",\"dose_ug\":1,\"at\":1}]}")
                     .ok());
}

TEST(vault_schema1_migrates_with_empty_labs) {
    const std::string old_text =
        "{\"schema\":1,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
        "\"height_mm\":1700,\"weight_g\":65000},\"doses\":[]}";
    const hrt::Vault old = hrt::decode_vault(old_text).value();
    EXPECT_TRUE(old.labs.empty());
    const std::string migrated = hrt::encode_vault(old).value();
    EXPECT_TRUE(migrated.find("\"schema\":4") != std::string::npos);
    EXPECT_TRUE(migrated.find("\"labs\":[]") != std::string::npos);
    EXPECT_TRUE(migrated.find("\"journal\":[]") != std::string::npos);
    EXPECT_TRUE(migrated.find("\"gonadectomy\":\"none\"") != std::string::npos);
    EXPECT_TRUE(migrated.find("\"baseline_testosterone_pg_ml\":0") != std::string::npos);
}

TEST(vault_schema2_labs_roundtrip_and_strictness) {
    const std::string profile = "{\"direction\":\"feminizing\",\"age_years\":28,"
                                "\"height_mm\":1700,\"weight_g\":65000}";
    const std::string good =
        "{\"schema\":2,\"profile\":" + profile + ",\"doses\":[],\"labs\":[{\"id\":1,"
        "\"analyte\":\"testosterone\",\"value_hundredths\":550000,\"unit\":\"pg/mL\","
        "\"at\":1767225600}]}";
    const hrt::Vault decoded = hrt::decode_vault(good).value();
    ASSERT_EQ(decoded.labs.size(), 1U);
    EXPECT_EQ(decoded.labs[0].value_hundredths, 550000);
    EXPECT_TRUE(decoded.journal.empty());
    const std::string migrated = hrt::encode_vault(decoded).value();
    EXPECT_TRUE(migrated.find("\"schema\":4") != std::string::npos);
    EXPECT_TRUE(migrated.find("\"journal\":[]") != std::string::npos);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":2,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"testosterone\","
                                "\"value_hundredths\":100,\"unit\":\"ng/dL\",\"at\":0}]}")
                  .error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":2,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"estradiol\","
                                "\"value_hundredths\":100,\"at\":0}]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":2,\"profile\":" + profile + ",\"doses\":[]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":3,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":2,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[{\"id\":1,\"id\":1,\"analyte\":"
                                "\"estradiol\",\"value_hundredths\":100,\"unit\":\"pg/mL\","
                                "\"at\":0}]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":2,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"estradiol\","
                                "\"value_hundredths\":1.5,\"unit\":\"pg/mL\",\"at\":0}]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":2,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"estradiol\","
                                "\"value_hundredths\":100,\"unit\":\"pg/mL\",\"at\":0},"
                                "{\"id\":1,\"analyte\":\"lh\",\"value_hundredths\":100,"
                                "\"unit\":\"mIU/mL\",\"at\":1}]}")
                  .error().code,
              hrt::ErrorCode::invalid_argument);
}

TEST(vault_schema3_journal_roundtrip_and_strictness) {
    const std::string profile = "{\"direction\":\"feminizing\",\"age_years\":28,"
                                "\"height_mm\":1700,\"weight_g\":65000}";
    const std::string good =
        "{\"schema\":3,\"profile\":" + profile + ",\"doses\":[],\"labs\":[],\"journal\":[{\"id\":1,"
        "\"at\":1767225600,\"text\":\"hello\\n\xE4\xBD\xA0\xE5\xA5\xBD\"}]}";
    const hrt::Vault decoded = hrt::decode_vault(good).value();
    ASSERT_EQ(decoded.journal.size(), 1U);
    EXPECT_EQ(decoded.journal[0].text, "hello\n\xE4\xBD\xA0\xE5\xA5\xBD");
    const std::string migrated = hrt::encode_vault(decoded).value();
    EXPECT_TRUE(migrated.find("\"schema\":4") != std::string::npos);
    EXPECT_TRUE(migrated.find("\"gonadectomy\":\"none\"") != std::string::npos);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":3,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":3,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[],\"journal\":[{\"id\":1,"
                                "\"at\":0,\"text\":\"x\",\"extra\":1}]}")
                  .error().code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":3,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[],\"journal\":[{\"id\":0,"
                                "\"at\":0,\"text\":\"x\"}]}")
                  .error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":3,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[],\"journal\":[{\"id\":1,"
                                "\"at\":0,\"text\":\"x\"},{\"id\":1,\"at\":1,\"text\":\"y\"}]}")
                  .error().code,
              hrt::ErrorCode::invalid_argument);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":3,\"profile\":" + profile +
                                ",\"doses\":[],\"labs\":[],\"journal\":[{\"id\":1,"
                                "\"at\":0,\"text\":\"\"}]}")
                  .error().code,
              hrt::ErrorCode::invalid_argument);
}

TEST(vault_schema4_profile_and_extra_labs_strictness) {
    const std::string old_profile = "{\"direction\":\"feminizing\",\"age_years\":28,"
                                    "\"height_mm\":1700,\"weight_g\":65000}";
    const std::string profile = "{\"direction\":\"feminizing\",\"age_years\":28,"
                                "\"height_mm\":1700,\"weight_g\":65000,"
                                "\"gonadectomy\":\"gonadectomy\","
                                "\"baseline_testosterone_pg_ml\":12345}";
    const std::string good =
        "{\"schema\":4,\"profile\":" + profile +
        ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"shbg\","
        "\"value_hundredths\":4125,\"unit\":\"nmol/L\",\"at\":0},{\"id\":2,"
        "\"analyte\":\"albumin\",\"value_hundredths\":430,\"unit\":\"g/dL\",\"at\":1}],"
        "\"journal\":[]}";
    const hrt::Vault decoded = hrt::decode_vault(good).value();
    EXPECT_EQ(decoded.profile.gonadectomy, hrt::Gonadectomy::gonadectomy);
    EXPECT_EQ(decoded.profile.baseline_testosterone_pg_ml, 12345);
    ASSERT_EQ(decoded.labs.size(), 2U);
    EXPECT_EQ(decoded.labs[0].unit, "nmol/L");
    EXPECT_EQ(decoded.labs[1].unit, "g/dL");
    EXPECT_EQ(hrt::encode_vault(decoded).value(), good);

    const std::string old_sextant =
        "{\"schema\":3,\"profile\":" + old_profile +
        ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"shbg\","
        "\"value_hundredths\":4125,\"unit\":\"nmol/L\",\"at\":0}],\"journal\":[]}";
    EXPECT_EQ(hrt::decode_vault(old_sextant).error().code, hrt::ErrorCode::corrupt_data);
    const std::string old_albumin =
        "{\"schema\":2,\"profile\":" + old_profile +
        ",\"doses\":[],\"labs\":[{\"id\":1,\"analyte\":\"albumin\","
        "\"value_hundredths\":430,\"unit\":\"g/dL\",\"at\":0}]}";
    EXPECT_EQ(hrt::decode_vault(old_albumin).error().code, hrt::ErrorCode::corrupt_data);

    const std::string missing_gonadectomy =
        "{\"schema\":4,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
        "\"height_mm\":1700,\"weight_g\":65000,\"baseline_testosterone_pg_ml\":0},"
        "\"doses\":[],\"labs\":[],\"journal\":[]}";
    EXPECT_EQ(hrt::decode_vault(missing_gonadectomy).error().code,
              hrt::ErrorCode::corrupt_data);
    const std::string extra_profile =
        "{\"schema\":4,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
        "\"height_mm\":1700,\"weight_g\":65000,\"gonadectomy\":\"none\","
        "\"baseline_testosterone_pg_ml\":0,\"extra\":1},"
        "\"doses\":[],\"labs\":[],\"journal\":[]}";
    EXPECT_EQ(hrt::decode_vault(extra_profile).error().code, hrt::ErrorCode::corrupt_data);
    const std::string bad_gonadectomy =
        "{\"schema\":4,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
        "\"height_mm\":1700,\"weight_g\":65000,\"gonadectomy\":\"none_orchiectomy\","
        "\"baseline_testosterone_pg_ml\":0},\"doses\":[],\"labs\":[],\"journal\":[]}";
    EXPECT_EQ(hrt::decode_vault(bad_gonadectomy).error().code,
              hrt::ErrorCode::invalid_argument);
    const std::string bad_baseline =
        "{\"schema\":4,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
        "\"height_mm\":1700,\"weight_g\":65000,\"gonadectomy\":\"none\","
        "\"baseline_testosterone_pg_ml\":-1},\"doses\":[],\"labs\":[],\"journal\":[]}";
    EXPECT_FALSE(hrt::decode_vault(bad_baseline).ok());
    const std::string old_schema_new_profile =
        "{\"schema\":3,\"profile\":" + profile +
        ",\"doses\":[],\"labs\":[],\"journal\":[]}";
    EXPECT_EQ(hrt::decode_vault(old_schema_new_profile).error().code,
              hrt::ErrorCode::corrupt_data);
}

TEST(next_lab_id_is_max_plus_one) {
    hrt::Vault v{};
    v.labs = {hrt::LabResult{1, hrt::Analyte::estradiol, 100, "pg/mL", hrt::Instant{0}},
              hrt::LabResult{4, hrt::Analyte::lh, 100, "mIU/mL", hrt::Instant{0}}};
    EXPECT_EQ(hrt::next_lab_id(v).value(), 5U);
    v.labs[1].id = std::numeric_limits<std::uint64_t>::max();
    EXPECT_EQ(hrt::next_lab_id(v).error().code, hrt::ErrorCode::out_of_range);
}

TEST(vault_decode_rejects_corrupt_and_strict_shape) {
    EXPECT_EQ(hrt::decode_vault("not json").error().code, hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":1,").error().code, hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{}").error().code, hrt::ErrorCode::corrupt_data);
    const std::string profile = "{\"direction\":\"feminizing\",\"age_years\":28,"
                                "\"height_mm\":1700,\"weight_g\":65000}";
    EXPECT_EQ(hrt::decode_vault("{\"schema\":1,\"profile\":" + profile +
                                ",\"doses\":[],\"extra\":1}")
                  .error()
                  .code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_EQ(hrt::decode_vault("{\"schema\":1,\"profile\":{\"direction\":\"feminizing\"},"
                                "\"doses\":[]}")
                  .error()
                  .code,
              hrt::ErrorCode::corrupt_data);
    EXPECT_FALSE(hrt::decode_vault("{\"schema\":1,\"profile\":" + profile +
                                   ",\"doses\":[{\"id\":0,\"drug\":\"x\",\"dose_ug\":1,\"at\":0}]}")
                     .ok());
    EXPECT_FALSE(hrt::decode_vault("{\"schema\":1,\"profile\":" + profile +
                                   ",\"doses\":[{\"id\":1,\"drug\":\"x\",\"dose_ug\":-1,\"at\":0}]}")
                     .ok());
    EXPECT_FALSE(hrt::decode_vault("{\"schema\":1,\"profile\":" + profile +
                                   ",\"doses\":[{\"id\":1,\"drug\":\"x\",\"dose_ug\":1,\"at\":-1}]}")
                     .ok());
    const std::string old_age = "{\"direction\":\"feminizing\",\"age_years\":131,"
                                "\"height_mm\":1700,\"weight_g\":65000}";
    EXPECT_EQ(hrt::decode_vault("{\"schema\":1,\"profile\":" + old_age + ",\"doses\":[]}")
                  .error()
                  .code,
              hrt::ErrorCode::out_of_range);
}

TEST(vault_encode_rejects_invalid_structurally) {
    hrt::Vault v{hrt::Profile{hrt::Direction::feminizing, 28, 1700, 65000},
                 {hrt::DoseEvent{1, "estradiol_oral", -1, hrt::Instant{1}}}};
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.doses[0] = hrt::DoseEvent{1, "", 1, hrt::Instant{1}};
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.doses[0] = hrt::DoseEvent{1, "x", 1, hrt::Instant{1}};
    v.doses.push_back(v.doses[0]);
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.doses[1].id = 2;
    EXPECT_TRUE(hrt::encode_vault(v).ok());
    v.doses[1].id = static_cast<std::uint64_t>(INT64_MAX) + 1U;
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.doses[1].id = 2;
    v.profile.height_mm = 100;
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.profile.height_mm = 1700;
    v.labs.push_back(hrt::LabResult{1, hrt::Analyte::estradiol, 100, "pg/mL", hrt::Instant{0}});
    EXPECT_TRUE(hrt::encode_vault(v).ok());
    v.labs.push_back(v.labs[0]);
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.labs[1].id = 2;
    v.labs[1].unit = "ng/mL";
    EXPECT_FALSE(hrt::encode_vault(v).ok());
    v.labs[1].unit = "pg/mL";
    v.labs[1].id = static_cast<std::uint64_t>(INT64_MAX) + 1U;
    EXPECT_FALSE(hrt::encode_vault(v).ok());
}

TEST(next_dose_id_uses_max_plus_one) {
    hrt::Vault empty{hrt::Profile{hrt::Direction::feminizing, 28, 1700, 65000}, {}};
    EXPECT_EQ(hrt::next_dose_id(empty).value(), 1ULL);
    empty.doses = {hrt::DoseEvent{2, "x", 1, hrt::Instant{1}},
                   hrt::DoseEvent{9, "x", 1, hrt::Instant{2}}};
    EXPECT_EQ(hrt::next_dose_id(empty).value(), 10ULL);
    empty.doses[0].id = UINT64_MAX;
    EXPECT_FALSE(hrt::next_dose_id(empty).ok());
}
