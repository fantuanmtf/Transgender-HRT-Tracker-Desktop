#pragma once

#include <filesystem>
#include <span>
#include <string>

#include "hrt/base/result.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/store/vault.h"
#include "hrt/store/vault_codec.h"
#include "hrt/store/vault_io.h"

namespace hrt {

inline Result<Vault> load_vault_file(const std::filesystem::path& path,
                                     std::span<const DrugSpec* const> catalog) {
    const auto text = read_text_file(path);
    if (!text.ok()) {
        return Result<Vault>::err(text.error().code, text.error().message);
    }
    auto decoded = decode_vault(text.value());
    if (!decoded.ok()) {
        return Result<Vault>::err(decoded.error().code, decoded.error().message);
    }
    for (const auto& dose : decoded.value().doses) {
        bool found = false;
        for (const DrugSpec* spec : catalog) {
            if (spec != nullptr && spec->id == dose.drug_id) {
                found = true;
                break;
            }
        }
        if (!found) {
            return Result<Vault>::err(ErrorCode::not_found,
                                      "dose " + std::to_string(dose.id) +
                                          " references unknown drug '" + dose.drug_id + "'");
        }
    }
    return decoded;
}

inline Status save_vault_file(const std::filesystem::path& path, const Vault& vault) {
    const auto encoded = encode_vault(vault);
    if (!encoded.ok()) {
        return Status::err(encoded.error().code, encoded.error().message);
    }
    return write_text_file_atomic(path, encoded.value());
}

}  // namespace hrt
