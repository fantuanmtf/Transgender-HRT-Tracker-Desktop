#pragma once

#include <iosfwd>

#include "hrt/app/calibration.h"

namespace hrt::cli {

void print_calibration_report(std::ostream& out, const CalibrationOutcome& outcome);

}  // namespace hrt::cli
