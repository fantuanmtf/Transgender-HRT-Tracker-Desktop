#pragma once

#include "hrt/drugs/common/drug_spec.h"

namespace hrt {

// Evidence: docs/pk/estradiol_sublingual.md
// F = 1 (convention); V/F = 5226.96709842706 L; ka = 6.75185535578736e-4 s^-1;
// ke = 7.89196595104244e-5 s^-1; lag = 0 s; 60-minute hold requirement.
inline constexpr DrugSpec kEstradiolSublingual{
    "estradiol_sublingual",
    "Estradiol (sublingual)",
    Direction::feminizing,
    "estrogen",
    Route::sublingual,
    Analyte::estradiol,
    60,
    BatemanParams{
        Fp::one(),
        Fp::from_ratio(522696709842706LL, 100000000000LL),
        Fp::from_ratio(675185535578736LL, 1000000000000000000LL),
        Fp::from_ratio(394598297552122LL, 5000000000000000000LL),
        0,
    },
    "docs/pk/estradiol_sublingual.md",
    "",
    "Model estimate only; do not change prescribed dose based on forecast output. Hold under tongue until dissolved (60-minute workflow assumption).",
};

}  // namespace hrt
