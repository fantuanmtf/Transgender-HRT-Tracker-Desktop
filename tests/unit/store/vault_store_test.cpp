#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "hrt/store/sealed_format.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"
#include "hrt/store/vault_io.h"
#include "hrt/store/vault_store.h"
#include "support/test.h"

using namespace hrt;

namespace {
Vault sample_vault() {
    return Vault{Profile{Direction::masculinizing, 30, 1750, 80000},
                 {DoseEvent{1, "testosterone_cypionate_im", 100000, Instant{1767225600}}}};
}
std::filesystem::path temp_path(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("hrt-store-test-" + name);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir / "vault.json";
}
}  // namespace

TEST(vault_mode_detects_plaintext_and_sealed_modes) {
    const std::string plain = encode_vault(sample_vault()).value();
    const auto plain_mode = detect_vault_mode(plain);
    EXPECT_TRUE(plain_mode.ok());
    EXPECT_EQ(plain_mode.value(), StorageMode::plaintext);

    for (StorageMode mode : {StorageMode::own_aes_rsa, StorageMode::gpg_pqc, StorageMode::openssl}) {
        const std::vector<std::uint8_t> meta = {1, 2, 3};
        const std::vector<std::uint8_t> cipher = {4, 5, 6};
        const std::string container = encode_sealed_container(mode, meta, cipher).value();
        const auto detected = detect_vault_mode(container);
        EXPECT_TRUE(detected.ok());
        EXPECT_EQ(detected.value(), mode);
        const auto parsed = decode_sealed_container(container).value();
        EXPECT_EQ(parsed.metadata, meta);
        EXPECT_EQ(parsed.ciphertext, cipher);
    }
}

TEST(vault_mode_rejects_corrupt_containers_and_json) {
    EXPECT_FALSE(detect_vault_mode("not json").ok());
    EXPECT_FALSE(detect_vault_mode("HRTV").ok());
    const char partial[] = {'H', 'R', 'T', 'V', 1, 3, 0, 0, 0, 0, 1};
    EXPECT_FALSE(detect_vault_mode(std::string(partial, sizeof partial)).ok());
    std::string trailing = encode_sealed_container(StorageMode::gpg_pqc, {}, {}).value();
    trailing.push_back('x');
    EXPECT_FALSE(detect_vault_mode(trailing).ok());
}

TEST(vault_bytes_file_roundtrip_and_mode_detection) {
    const auto path = temp_path("bytes");
    const std::string bytes("HRTV\0binary\0payload", 19);
    EXPECT_TRUE(write_bytes_atomic(path, bytes).ok());
    const auto read = read_text_file(path);
    EXPECT_TRUE(read.ok());
    EXPECT_EQ(read.value(), bytes);
    std::filesystem::remove_all(path.parent_path());
}

TEST(vault_store_detects_file_mode) {
    const auto path = temp_path("mode");
    const std::string container =
        encode_sealed_container(StorageMode::own_aes_rsa, {1}, {2}).value();
    EXPECT_TRUE(write_bytes_atomic(path, container).ok());
    const auto mode = detect_vault_file_mode(path);
    EXPECT_TRUE(mode.ok());
    EXPECT_EQ(mode.value(), StorageMode::own_aes_rsa);
    std::filesystem::remove_all(path.parent_path());
}
