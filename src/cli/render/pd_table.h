#pragma once

#include <ostream>
#include <vector>

#include "hrt/pd/pd_forecast.h"

namespace hrt::cli {

void print_pd_table(std::ostream& out, const std::vector<hrt::PdRow>& rows);

}  // namespace hrt::cli
