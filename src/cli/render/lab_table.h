#pragma once

#include <ostream>
#include <vector>

#include "hrt/model/lab_result.h"

namespace hrt::cli {

void print_lab_table(std::ostream& out, const std::vector<hrt::LabResult>& labs);

}  // namespace hrt::cli
