#include "render/forecast_table.h"

#include <array>
#include <string>

#include "hrt/base/pgml.h"
#include "hrt/base/time.h"

namespace hrt::cli {
namespace {

std::string padded(const std::string& cell, std::size_t width) {
    if (cell.size() >= width) return cell;
    return cell + std::string(width - cell.size(), ' ');
}

void print_row(std::ostream& out, const std::array<std::string, 3>& cells,
               const std::array<std::size_t, 3>& widths) {
    out << padded(cells[0], widths[0]) << " | " << padded(cells[1], widths[1]) << " | "
        << padded(cells[2], widths[2]) << '\n';
}

}  // namespace

void print_forecast_table(std::ostream& out, const std::vector<hrt::ForecastRow>& rows) {
    std::array<std::string, 3> header{"TIME (UTC)", "ESTRADIOL (pg/mL)",
                                      "TESTOSTERONE (pg/mL)"};
    std::vector<std::array<std::string, 3>> cells;
    cells.reserve(rows.size());
    std::array<std::size_t, 3> widths{header[0].size(), header[1].size(), header[2].size()};
    for (const hrt::ForecastRow& row : rows) {
        std::array<std::string, 3> line{};
        line[0] = hrt::format_instant(row.at);
        if (!row.levels.empty()) line[1] = hrt::format_pg_ml(row.levels[0].value);
        if (row.levels.size() > 1) line[2] = hrt::format_pg_ml(row.levels[1].value);
        for (std::size_t column = 0; column < 3; ++column) {
            if (line[column].size() > widths[column]) widths[column] = line[column].size();
        }
        cells.push_back(std::move(line));
    }
    print_row(out, header, widths);
    for (const auto& line : cells) print_row(out, line, widths);
}

}  // namespace hrt::cli
