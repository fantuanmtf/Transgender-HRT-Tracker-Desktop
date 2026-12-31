#pragma once

#include <ostream>
#include <vector>

#include "hrt/app/forecast.h"

namespace hrt::cli {

void print_forecast_table(std::ostream& out, const std::vector<hrt::ForecastRow>& rows);

}  // namespace hrt::cli
