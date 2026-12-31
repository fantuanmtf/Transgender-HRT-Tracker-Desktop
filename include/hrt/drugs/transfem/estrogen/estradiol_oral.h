#pragma once

#include "hrt/drugs/common/drug_spec.h"

namespace hrt {

// Evidence: docs/pk/estradiol_oral.md
// F = 0.049; V = 727.283153453544 L; ka = 5.03170109612940e-5 s^-1;
// ke = 2.27399872168015e-5 s^-1; lag = 0 s; no dose ceiling.
inline constexpr DrugSpec kEstradiolOral{
    "estradiol_oral",
    "Estradiol (oral)",
    Direction::feminizing,
    "estrogen",
    Route::oral,
    Analyte::estradiol,
    0,
    BatemanParams{
        Fp::from_ratio(49, 1000),
        Fp::from_ratio(727283153453544LL, 1000000000000LL),
        Fp::from_ratio(50317010961294LL, 1000000000000000000LL),
        Fp::from_ratio(45479974433603LL, 2000000000000000000LL),
        0,
    },
    "docs/pk/estradiol_oral.md",
    "",
    "Model estimate only; do not change prescribed dose based on forecast output. Oral estradiol hepatic effects are not modeled here.",
};

}  // namespace hrt
