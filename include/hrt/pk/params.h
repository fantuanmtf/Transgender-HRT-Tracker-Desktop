#pragma once

#include <cstdint>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"

namespace hrt {

// One-compartment first-order absorption/elimination parameters.
// Drug descriptors must cite docs/pk/evidence.md for every value.
struct BatemanParams {
    Fp bioavailability;          // F, (0, 1]
    Fp volume_l;                 // V, litres, > 0
    Fp ka_per_second;            // absorption/release rate, > 0
    Fp ke_per_second;            // elimination rate, > 0
    std::int64_t lag_seconds{};  // >= 0
};

inline Result<void> validate_bateman_params(const BatemanParams& params) {
    if (params.bioavailability <= Fp::zero() || params.bioavailability > Fp::one()) {
        return Result<void>::err(ErrorCode::invalid_argument,
                                 "bioavailability must be in (0, 1]");
    }
    if (params.volume_l <= Fp::zero()) {
        return Result<void>::err(ErrorCode::invalid_argument, "volume must be positive");
    }
    if (params.ka_per_second <= Fp::zero()) {
        return Result<void>::err(ErrorCode::invalid_argument,
                                 "absorption rate must be positive");
    }
    if (params.ke_per_second <= Fp::zero()) {
        return Result<void>::err(ErrorCode::invalid_argument,
                                 "elimination rate must be positive");
    }
    if (params.lag_seconds < 0) {
        return Result<void>::err(ErrorCode::invalid_argument, "lag must be non-negative");
    }
    return Result<void>::success();
}

}  // namespace hrt
