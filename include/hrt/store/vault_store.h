#pragma once

#include <string_view>

#include "hrt/base/result.h"
#include "hrt/store/sealed_format.h"
#include "hrt/store/vault_codec.h"
#include "hrt/store/vault_io.h"

namespace hrt {

inline Result<StorageMode> detect_vault_mode(std::string_view bytes) {
    if (bytes.size() >= 4 && bytes.substr(0, 4) == "HRTV") {
        const auto container = decode_sealed_container(bytes);
        if (!container.ok()) {
            return Result<StorageMode>::err(container.error().code, container.error().message);
        }
        return Result<StorageMode>::ok(container.value().mode);
    }
    const auto vault = decode_vault(bytes);
    if (!vault.ok()) {
        return Result<StorageMode>::err(ErrorCode::corrupt_data, "unrecognised vault format");
    }
    return Result<StorageMode>::ok(StorageMode::plaintext);
}

inline Result<StorageMode> detect_vault_file_mode(const std::filesystem::path& path) {
    const auto bytes = read_text_file(path);
    if (!bytes.ok()) return Result<StorageMode>::err(bytes.error().code, bytes.error().message);
    return detect_vault_mode(bytes.value());
}

}  // namespace hrt
