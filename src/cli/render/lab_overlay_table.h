#pragma once

#include <ostream>
#include <vector>

#include "hrt/app/lab_overlay.h"

namespace hrt::cli {

void print_lab_overlay_table(std::ostream& out, const std::vector<LabOverlayRow>& rows);

}  // namespace hrt::cli
