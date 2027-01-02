#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "hrt/app/key_service.h"
#include "hrt/app/vault_session.h"
#include "hrt/drugs/catalog.h"
#include "hrt/store/own_envelope.h"
#include "hrt/store/vault_codec.h"
#include "hrt/store/vault_io.h"
#include "support/test.h"
#include "vectors/rsa4096_fixture.h"

using namespace hrt;

namespace {
std::vector<std::uint8_t> from_hex(const char* hex) {
    std::vector<std::uint8_t> out;
    auto nibble = [](char c) -> std::uint8_t {
        if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
        return static_cast<std::uint8_t>(c - 'A' + 10);
    };
    const std::size_t n = std::strlen(hex);
    for (std::size_t i = 0; i + 1 < n; i += 2) {
        out.push_back(static_cast<std::uint8_t>((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
    }
    return out;
}
hrt_rsa_private_key fixture_private() {
    hrt_rsa_private_key key{};
    const auto n = from_hex(hrt_test_fixture::kRsaFixtureNHex);
    const auto d = from_hex(hrt_test_fixture::kRsaFixtureDHex);
    const auto p = from_hex(hrt_test_fixture::kRsaFixturePHex);
    const auto q = from_hex(hrt_test_fixture::kRsaFixtureQHex);
    std::memcpy(key.n, n.data(), 512);
    std::memcpy(key.d, d.data(), 512);
    std::memcpy(key.p, p.data(), 256);
    std::memcpy(key.q, q.data(), 256);
    key.e = 65537;
    return key;
}
Vault sample_vault() {
    return Vault{Profile{Direction::feminizing, 28, 1700, 65000},
                 {DoseEvent{1, "estradiol_oral", 2000, Instant{1767225600}}},
                 {LabResult{1, Analyte::testosterone, 550000, "pg/mL", Instant{1767312000}}},
                 {JournalEntry{1, Instant{1767312000}, "note"}}};
}
std::filesystem::path temp_vault(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("hrt-session-test-" + name);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir / "vault.json";
}
}  // namespace

TEST(vault_session_plaintext_does_not_prompt_and_saves) {
    const auto path = temp_vault("plain");
    ASSERT_TRUE(save_vault_file(path, sample_vault()).ok());
    int prompts = 0;
    const auto opened = open_vault_session(path, all_drugs(), [&](std::string_view) {
        ++prompts;
        return Result<std::string>::err(ErrorCode::internal, "should not prompt");
    });
    ASSERT_TRUE(opened.ok());
    EXPECT_EQ(opened.value().mode, StorageMode::plaintext);
    EXPECT_EQ(prompts, 0);
    VaultSession session = opened.value();
    session.vault.profile.age_years = 31;
    ASSERT_TRUE(save_vault_session(session).ok());
    const auto loaded = load_vault_file(path, all_drugs());
    ASSERT_TRUE(loaded.ok());
    EXPECT_EQ(loaded.value().profile.age_years, 31U);
    ASSERT_EQ(loaded.value().labs.size(), 1U);
    EXPECT_EQ(loaded.value().labs[0].value_hundredths, 550000);
    ASSERT_EQ(loaded.value().journal.size(), 1U);
    EXPECT_EQ(loaded.value().journal[0].text, "note");
    std::filesystem::remove_all(path.parent_path());
}

TEST(vault_session_own_prompts_once_and_resaves) {
    const auto path = temp_vault("own");
    const std::string password = "session password 123";
    const std::string duress = "session duress 456";
    const auto sealed = seal_own_vault_with_key(sample_vault(), fixture_private(), password, duress);
    ASSERT_TRUE(sealed.ok());
    ASSERT_TRUE(write_bytes_atomic(path, sealed.value()).ok());
    int prompts = 0;
    const auto opened = open_vault_session(path, all_drugs(), [&](std::string_view prompt) {
        ++prompts;
        EXPECT_FALSE(prompt.empty());
        return Result<std::string>::ok(password);
    });
    ASSERT_TRUE(opened.ok());
    EXPECT_EQ(prompts, 1);
    EXPECT_EQ(opened.value().mode, StorageMode::own_aes_rsa);
    EXPECT_TRUE(opened.value().has_private_key);
    VaultSession session = opened.value();
    session.vault.profile.age_years = 33;
    ASSERT_TRUE(save_vault_session(session).ok());
    EXPECT_EQ(prompts, 1);
    EXPECT_FALSE(read_text_file(path).value().starts_with("{"));

    const auto reopened = open_vault_session(path, all_drugs(), [&](std::string_view) {
        return Result<std::string>::ok(password);
    });
    ASSERT_TRUE(reopened.ok());
    EXPECT_EQ(reopened.value().vault.profile.age_years, 33U);
    ASSERT_EQ(reopened.value().vault.labs.size(), 1U);
    EXPECT_EQ(reopened.value().vault.labs[0].value_hundredths, 550000);
    ASSERT_EQ(reopened.value().vault.journal.size(), 1U);
    EXPECT_EQ(reopened.value().vault.journal[0].text, "note");
    std::filesystem::remove_all(path.parent_path());
}

TEST(vault_session_wrong_password_and_duress) {
    const auto path = temp_vault("wrong");
    const std::string password = "session password 123";
    const std::string duress = "session duress 456";
    ASSERT_TRUE(write_bytes_atomic(path, seal_own_vault_with_key(sample_vault(), fixture_private(),
                                                                 password, duress)
                                             .value())
                    .ok());
    const std::string original = read_text_file(path).value();
    const auto wrong = open_vault_session(path, all_drugs(), [&](std::string_view) {
        return Result<std::string>::ok(std::string("wrong password"));
    });
    ASSERT_FALSE(wrong.ok());
    EXPECT_EQ(wrong.error().code, ErrorCode::corrupt_data);
    EXPECT_EQ(read_text_file(path).value(), original);

    const auto wiped = open_vault_session(path, all_drugs(), [&](std::string_view) {
        return Result<std::string>::ok(duress);
    });
    ASSERT_FALSE(wiped.ok());
    EXPECT_EQ(wiped.error().code, ErrorCode::corrupt_data);
    std::error_code ec;
    EXPECT_FALSE(std::filesystem::exists(path, ec));
    std::filesystem::remove_all(path.parent_path());
}

TEST(key_service_plaintext_bytes_roundtrip) {
    const auto bytes = make_plaintext_vault_bytes(sample_vault());
    ASSERT_TRUE(bytes.ok());
    const auto decoded = decode_vault(bytes.value());
    ASSERT_TRUE(decoded.ok());
    EXPECT_EQ(decoded.value(), sample_vault());
}
