#include "render/lab_table.h"

#include <array>
#include <string>

#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/model/lab_result.h"

namespace hrt::cli {
namespace {

std::string padded(const std::string& cell, std::size_t width) {
    if (cell.size() >= width) return cell;
    return cell + std::string(width - cell.size(), ' ');
}

void print_row(std::ostream& out, const std::array<std::string, 4>& cells,
               const std::array<std::size_t, 4>& widths) {
    out << padded(cells[0], widths[0]) << " | " << padded(cells[1], widths[1]) << " | "
        << padded(cells[2], widths[2]) << " | " << padded(cells[3], widths[3]) << '\n';
}

}  // namespace

void print_lab_table(std::ostream& out, const std::vector<hrt::LabResult>& labs) {
    std::array<std::string, 4> header{"ID", "AT (UTC)", "ANALYTE", "VALUE"};
    std::vector<std::array<std::string, 4>> rows;
    rows.reserve(labs.size());
    std::array<std::size_t, 4> widths{header[0].size(), header[1].size(), header[2].size(),
                                      header[3].size()};
    for (const hrt::LabResult& lab : labs) {
        std::array<std::string, 4> line{std::to_string(lab.id), hrt::format_instant(lab.at),
                                        std::string(hrt::to_string(lab.analyte)),
                                        hrt::format_lab_value(lab)};
        for (std::size_t column = 0; column < 4; ++column) {
            if (line[column].size() > widths[column]) widths[column] = line[column].size();
        }
        rows.push_back(std::move(line));
    }
    print_row(out, header, widths);
    for (const auto& line : rows) print_row(out, line, widths);
}

}  // namespace hrt::cli
