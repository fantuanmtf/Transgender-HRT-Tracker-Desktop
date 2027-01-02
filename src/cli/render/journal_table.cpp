#include "render/journal_table.h"

#include <array>
#include <string>

#include "hrt/base/time.h"

namespace hrt::cli {
namespace {

std::string padded(const std::string& cell, std::size_t width) {
    if (cell.size() >= width) return cell;
    return cell + std::string(width - cell.size(), ' ');
}

std::size_t utf8_sequence_length(unsigned char lead) noexcept {
    if (lead <= 0x7F) return 1;
    if ((lead & 0xE0U) == 0xC0U) return 2;
    if ((lead & 0xF0U) == 0xE0U) return 3;
    if ((lead & 0xF8U) == 0xF0U) return 4;
    return 1;
}

void print_row(std::ostream& out, const std::array<std::string, 3>& cells,
               const std::array<std::size_t, 3>& widths) {
    out << padded(cells[0], widths[0]) << " | " << padded(cells[1], widths[1]) << " | "
        << padded(cells[2], widths[2]) << '\n';
}

}  // namespace

std::string escape_journal_preview(std::string_view text, std::size_t max_bytes) {
    std::string out;
    bool truncated = false;
    std::size_t i = 0;
    while (i < text.size()) {
        const char ch = text[i];
        std::string_view escaped;
        if (ch == '\n') {
            escaped = "\\n";
            ++i;
        } else if (ch == '\r') {
            escaped = "\\r";
            ++i;
        } else if (ch == '\t') {
            escaped = "\\t";
            ++i;
        } else {
            const std::size_t length =
                utf8_sequence_length(static_cast<unsigned char>(ch));
            escaped = text.substr(i, length);
            i += length;
        }
        if (out.size() + escaped.size() > max_bytes) {
            truncated = true;
            break;
        }
        out.append(escaped);
    }
    if (truncated || i < text.size()) out += "...";
    return out;
}

void print_journal_table(std::ostream& out, const std::vector<hrt::JournalEntry>& entries) {
    std::array<std::string, 3> header{"ID", "AT (UTC)", "PREVIEW"};
    std::vector<std::array<std::string, 3>> rows;
    rows.reserve(entries.size());
    std::array<std::size_t, 3> widths{header[0].size(), header[1].size(), header[2].size()};
    for (const hrt::JournalEntry& entry : entries) {
        std::array<std::string, 3> line{std::to_string(entry.id), hrt::format_instant(entry.at),
                                        escape_journal_preview(entry.text)};
        for (std::size_t column = 0; column < 3; ++column) {
            if (line[column].size() > widths[column]) widths[column] = line[column].size();
        }
        rows.push_back(std::move(line));
    }
    print_row(out, header, widths);
    for (const auto& line : rows) print_row(out, line, widths);
}

}  // namespace hrt::cli
