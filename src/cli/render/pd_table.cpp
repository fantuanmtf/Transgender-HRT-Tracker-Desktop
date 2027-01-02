#include "render/pd_table.h"

#include <array>
#include <string>

#include "hrt/base/decimal_format.h"
#include "hrt/base/pgml.h"
#include "hrt/base/time.h"

namespace hrt::cli {
namespace {

constexpr std::size_t kColumns = 7;

std::string padded(const std::string& cell, std::size_t width) {
    if (cell.size() >= width) return cell;
    return cell + std::string(width - cell.size(), ' ');
}

void print_row(std::ostream& out, const std::array<std::string, kColumns>& cells,
               const std::array<std::size_t, kColumns>& widths) {
    for (std::size_t i = 0; i < kColumns; ++i) {
        if (i != 0) out << " | ";
        out << padded(cells[i], widths[i]);
    }
    out << '\n';
}

std::string format_pgml(Fp value) {
    return format_pg_ml(pgml_from_fp(value, value == Fp::max()));
}

std::string format_nmol_l(Fp value) {
    const PgMl rounded = pgml_from_fp(value, value == Fp::max());
    std::string text = format_scaled_decimal(rounded.hundredths, 2) + " nmol/L";
    if (rounded.capped) text += " [capped]";
    return text;
}

}  // namespace

void print_pd_table(std::ostream& out, const std::vector<hrt::PdRow>& rows) {
    std::array<std::string, kColumns> header{
        "TIME (UTC)", "SHBG (nmol/L)", "E2 FREE (pg/mL)", "E2 BIO (pg/mL)",
        "T TOTAL (pg/mL)", "T FREE (pg/mL)", "T BIO (pg/mL)"};
    std::array<std::size_t, kColumns> widths{};
    for (std::size_t i = 0; i < kColumns; ++i) widths[i] = header[i].size();
    std::vector<std::array<std::string, kColumns>> cells;
    cells.reserve(rows.size());
    for (const PdRow& row : rows) {
        std::array<std::string, kColumns> line{
            format_instant(row.at),
            format_nmol_l(row.shbg_nmol_l),
            format_pgml(row.e2_free_pg_ml),
            format_pgml(row.e2_bio_pg_ml),
            format_pgml(row.t_total_pg_ml),
            format_pgml(row.t_free_pg_ml),
            format_pgml(row.t_bio_pg_ml)};
        for (std::size_t i = 0; i < kColumns; ++i) {
            if (line[i].size() > widths[i]) widths[i] = line[i].size();
        }
        cells.push_back(std::move(line));
    }
    print_row(out, header, widths);
    for (const auto& line : cells) print_row(out, line, widths);
}

}  // namespace hrt::cli
