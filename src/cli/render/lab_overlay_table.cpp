#include "render/lab_overlay_table.h"

#include <array>
#include <string>

#include "hrt/base/pgml.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"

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

void print_lab_overlay_table(std::ostream& out, const std::vector<LabOverlayRow>& rows) {
    std::array<std::string, 4> header{"TIME (UTC)", "ANALYTE", "MEASURED (pg/mL)",
                                      "PRIOR MODEL (pg/mL)"};
    std::array<std::size_t, 4> widths{header[0].size(), header[1].size(), header[2].size(),
                                      header[3].size()};
    std::vector<std::array<std::string, 4>> cells;
    cells.reserve(rows.size());
    for (const LabOverlayRow& row : rows) {
        std::array<std::string, 4> line{};
        line[0] = format_instant(row.at);
        line[1] = to_string(row.analyte);
        line[2] = format_pg_ml(row.measured);
        line[3] = format_pg_ml(row.prior_model);
        for (std::size_t column = 0; column < 4; ++column) {
            if (line[column].size() > widths[column]) widths[column] = line[column].size();
        }
        cells.push_back(std::move(line));
    }
    out << "Measured labs in range\n";
    print_row(out, header, widths);
    for (const auto& line : cells) print_row(out, line, widths);
}

}  // namespace hrt::cli
