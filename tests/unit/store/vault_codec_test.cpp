#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"
#include "support/test.h"

TEST(vault_roundtrip_and_schema) {
    hrt::Vault v{hrt::Profile{hrt::Direction::feminizing, 28, 1700, 65000},
                 {hrt::DoseEvent{1, "estradiol_oral", 2000, hrt::Instant{1767225600}}}};
    const std::string text = hrt::encode_vault(v).value();
    EXPECT_TRUE(text.find('.') == std::string::npos);
    EXPECT_EQ(text,
              "{\"schema\":1,\"profile\":{\"direction\":\"feminizing\",\"age_years\":28,"
              "\"height_mm\":1700,\"weight_g\":65000},\"doses\":[{\"id\":1,"
              "\"drug\":\"estradiol_oral\",\"dose_ug\":2000,\"at\":1767225600}]}");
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
