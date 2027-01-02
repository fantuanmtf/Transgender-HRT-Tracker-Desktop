#pragma once

#include "hrt/drugs/common/drug_spec.h"

namespace hrt {

// Evidence: docs/pk/testosterone_cypionate_im.md
// F = 1 (convention); V/F = 14400 L; ka = 1.22 day^-1 = 61/4320000 s^-1;
// ke = (2.6/14.4) day^-1 = 13/6220800 s^-1; lag = 0 s; no dose ceiling.
// Dose is the testosterone cypionate ester, not testosterone base.
inline constexpr DrugSpec kTestosteroneCypionateIm{
    "testosterone_cypionate_im",
    "Testosterone cypionate (IM)",
    Direction::masculinizing,
    "androgen",
    Route::intramuscular,
    Analyte::testosterone,
    0,
    BatemanParams{
        Fp::one(),
        Fp::from_int(14400),
        Fp::from_ratio(61, 4320000),
        Fp::from_ratio(13, 6220800),
        0,
    },
    "docs/pk/testosterone_cypionate_im.md",
    "",
    "Model estimate only; do not change prescribed dose based on forecast output. Dose is cypionate ester; injection technique and hematocrit effects are not modeled.",
};

}  // namespace hrt
