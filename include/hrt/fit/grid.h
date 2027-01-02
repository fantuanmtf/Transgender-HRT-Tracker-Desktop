#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

#include "hrt/base/fp.h"
#include "hrt/base/fp_exp.h"
#include "hrt/base/result.h"

namespace hrt {

struct ParameterGrid {
    Fp t_min;
    Fp t_step;
    std::size_t count;
};

inline Result<ParameterGrid> make_log2_grid(Fp t_min, Fp t_max, std::size_t count) {
    if (count < 2) {
        return Result<ParameterGrid>::err(ErrorCode::invalid_argument,
                                          "grid requires at least two points");
    }
    if (t_min >= t_max) {
        return Result<ParameterGrid>::err(ErrorCode::invalid_argument,
                                          "grid minimum must be below maximum");
    }
    if (count > static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max())) {
        return Result<ParameterGrid>::err(ErrorCode::out_of_range, "grid too large");
    }
    const Fp span = sat_sub(t_max, t_min);
    const Fp intervals = Fp::from_int(static_cast<std::int64_t>(count - 1));
    const Fp step = sat_div(span, intervals);
    if (step <= Fp::zero()) {
        return Result<ParameterGrid>::err(ErrorCode::out_of_range, "grid step underflow");
    }
    return Result<ParameterGrid>::ok(ParameterGrid{t_min, step, count});
}

inline Fp grid_t(const ParameterGrid& grid, std::size_t index) {
    const Fp position = sat_mul(grid.t_step, Fp::from_int(static_cast<std::int64_t>(index)));
    return sat_add(grid.t_min, position);
}

inline Fp factor_from_log2(Fp t) {
    return fp_exp(sat_mul(t, kLn2));
}

}  // namespace hrt
