#pragma once

#include <cstdint>
#include <string>

#include "hrt/base/result.h"
#include "hrt/base/time.h"

namespace hrt {

struct DoseEvent {
    std::uint64_t id{};
    std::string drug_id;
    std::int64_t dose_ug{};
    Instant at{};
    bool operator==(const DoseEvent&) const = default;
};

inline Status validate_dose_event(const DoseEvent& event) {
    if (event.id == 0) return Status::err(ErrorCode::invalid_argument, "dose id must be at least 1");
    if (event.drug_id.empty()) return Status::err(ErrorCode::invalid_argument, "drug id must not be empty");
    if (event.dose_ug < 0) return Status::err(ErrorCode::invalid_argument, "dose must not be negative");
    if (event.at.seconds < kMinInstantSeconds || event.at.seconds > kMaxInstantSeconds) {
        return Status::err(ErrorCode::out_of_range, "dose time is outside the supported range");
    }
    return Status::ok(std::monostate{});
}

}  // namespace hrt
