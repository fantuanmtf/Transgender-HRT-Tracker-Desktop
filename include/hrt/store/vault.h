#pragma once

#include <cstdint>
#include <limits>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/journal_entry.h"
#include "hrt/model/lab_result.h"
#include "hrt/model/profile.h"

namespace hrt {

inline constexpr std::int64_t kVaultSchema = 4;

struct Vault {
    Profile profile;
    std::vector<DoseEvent> doses;
    std::vector<LabResult> labs{};
    std::vector<JournalEntry> journal{};
    bool operator==(const Vault&) const = default;
};

inline Result<std::uint64_t> next_dose_id(const Vault& vault) {
    std::uint64_t maximum = 0;
    for (const auto& dose : vault.doses) {
        if (dose.id > maximum) maximum = dose.id;
    }
    if (maximum == std::numeric_limits<std::uint64_t>::max()) {
        return Result<std::uint64_t>::err(ErrorCode::out_of_range, "dose id space exhausted");
    }
    return Result<std::uint64_t>::ok(maximum + 1U);
}

inline Result<std::uint64_t> next_lab_id(const Vault& vault) {
    std::uint64_t maximum = 0;
    for (const auto& lab : vault.labs) {
        if (lab.id > maximum) maximum = lab.id;
    }
    if (maximum == std::numeric_limits<std::uint64_t>::max()) {
        return Result<std::uint64_t>::err(ErrorCode::out_of_range, "lab id space exhausted");
    }
    return Result<std::uint64_t>::ok(maximum + 1U);
}

inline Result<std::uint64_t> next_journal_id(const Vault& vault) {
    std::uint64_t maximum = 0;
    for (const auto& entry : vault.journal) {
        if (entry.id > maximum) maximum = entry.id;
    }
    if (maximum == std::numeric_limits<std::uint64_t>::max()) {
        return Result<std::uint64_t>::err(ErrorCode::out_of_range,
                                          "journal id space exhausted");
    }
    return Result<std::uint64_t>::ok(maximum + 1U);
}

}  // namespace hrt
