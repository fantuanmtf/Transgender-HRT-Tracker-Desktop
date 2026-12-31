#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/model/journal_entry.h"
#include "hrt/model/lab_result.h"

namespace hrt {

struct CsvLabRow {
    Analyte analyte{Analyte::estradiol};
    std::int64_t value_hundredths{0};
    std::string unit;
    Instant at{};
    bool operator==(const CsvLabRow&) const = default;
};

namespace lab_csv_detail {

struct Field {
    std::string text;
    std::size_t line{1};
    bool quoted{false};
};

inline Result<std::vector<Field>> parse_record(std::string_view text, std::size_t& pos,
                                                std::size_t& line) {
    std::vector<Field> fields;
    Field current{};
    current.line = line;
    bool field_started = false;
    bool quoted = false;
    bool closed_quote = false;
    const std::size_t start_line = line;
    while (pos < text.size()) {
        const char ch = text[pos];
        if (quoted) {
            if (ch == '"') {
                if (pos + 1 < text.size() && text[pos + 1] == '"') {
                    current.text.push_back('"');
                    pos += 2;
                } else {
                    quoted = false;
                    closed_quote = true;
                    ++pos;
                }
            } else {
                if (ch == '\n') ++line;
                current.text.push_back(ch);
                ++pos;
            }
            continue;
        }
        if (ch == '\r' || ch == '\n') {
            if (ch == '\r' && pos + 1 < text.size() && text[pos + 1] == '\n') ++pos;
            ++pos;
            ++line;
            fields.push_back(std::move(current));
            return Result<std::vector<Field>>::ok(fields);
        }
        if (ch == ',') {
            if (closed_quote || !field_started) {
                fields.push_back(std::move(current));
                current = Field{};
                current.line = line;
                field_started = false;
                closed_quote = false;
                ++pos;
                continue;
            }
            fields.push_back(std::move(current));
            current = Field{};
            current.line = line;
            field_started = false;
            ++pos;
            continue;
        }
        if (ch == '"') {
            if (field_started) {
                return Result<std::vector<Field>>::err(
                    ErrorCode::invalid_argument,
                    "line " + std::to_string(start_line) +
                        ": unexpected quote in unquoted CSV field");
            }
            quoted = true;
            field_started = true;
            current.quoted = true;
            ++pos;
            continue;
        }
        if (closed_quote) {
            return Result<std::vector<Field>>::err(
                ErrorCode::invalid_argument,
                "line " + std::to_string(start_line) +
                    ": unexpected characters after closing quote");
        }
        if (!field_started) field_started = true;
        current.text.push_back(ch);
        ++pos;
    }
    if (quoted) {
        return Result<std::vector<Field>>::err(
            ErrorCode::invalid_argument,
            "line " + std::to_string(start_line) + ": unterminated quoted CSV field");
    }
    if (field_started || closed_quote || !fields.empty()) {
        fields.push_back(std::move(current));
    }
    return Result<std::vector<Field>>::ok(fields);
}

inline bool blank_record(const std::vector<Field>& fields) {
    return fields.size() == 1 && fields[0].text.empty() && !fields[0].quoted;
}

}  // namespace lab_csv_detail

inline Result<std::vector<CsvLabRow>> parse_lab_csv(std::string_view text) {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        return Result<std::vector<CsvLabRow>>::err(
            ErrorCode::invalid_argument, "line 1: UTF-8 BOM is not allowed in lab CSV");
    }
    if (!journal_detail::valid_utf8(text)) {
        std::size_t error_line = 1;
        std::size_t start = 0;
        while (start <= text.size()) {
            const std::size_t newline = text.find('\n', start);
            const std::size_t end = newline == std::string_view::npos ? text.size() : newline;
            if (!journal_detail::valid_utf8(text.substr(start, end - start))) break;
            if (newline == std::string_view::npos) break;
            start = newline + 1;
            ++error_line;
        }
        return Result<std::vector<CsvLabRow>>::err(
            ErrorCode::invalid_argument,
            "line " + std::to_string(error_line) + ": lab CSV must be valid UTF-8");
    }
    std::size_t pos = 0;
    std::size_t line = 1;
    std::vector<CsvLabRow> rows;
    bool have_header = false;
    while (pos < text.size()) {
        const auto record = lab_csv_detail::parse_record(text, pos, line);
        if (!record.ok()) {
            return Result<std::vector<CsvLabRow>>::err(record.error().code,
                                                       record.error().message);
        }
        if (lab_csv_detail::blank_record(record.value())) continue;
        if (!have_header) {
            const auto& fields = record.value();
            if (fields.size() != 4 || fields[0].text != "analyte" ||
                fields[1].text != "value" || fields[2].text != "unit" ||
                fields[3].text != "at") {
                return Result<std::vector<CsvLabRow>>::err(
                    ErrorCode::invalid_argument,
                    "line " + std::to_string(fields.empty() ? 1 : fields[0].line) +
                        ": CSV header must be exactly analyte,value,unit,at");
            }
            have_header = true;
            continue;
        }
        const auto& fields = record.value();
        const std::size_t record_line = fields.empty() ? line : fields[0].line;
        if (fields.size() != 4) {
            return Result<std::vector<CsvLabRow>>::err(
                ErrorCode::invalid_argument,
                "line " + std::to_string(record_line) + ": expected exactly 4 fields");
        }
        if (rows.size() >= 10000) {
            return Result<std::vector<CsvLabRow>>::err(
                ErrorCode::invalid_argument,
                "line " + std::to_string(record_line) +
                    ": lab CSV cannot contain more than 10000 data rows");
        }
        const auto analyte = parse_analyte(fields[0].text);
        if (!analyte.ok()) {
            return Result<std::vector<CsvLabRow>>::err(
                ErrorCode::invalid_argument,
                "line " + std::to_string(record_line) + ": " + analyte.error().message);
        }
        const auto value = parse_lab_value(analyte.value(), fields[1].text, fields[2].text);
        if (!value.ok()) {
            return Result<std::vector<CsvLabRow>>::err(
                ErrorCode::invalid_argument,
                "line " + std::to_string(record_line) + ": " + value.error().message);
        }
        const auto at = parse_instant(fields[3].text);
        if (!at.ok()) {
            return Result<std::vector<CsvLabRow>>::err(
                ErrorCode::invalid_argument,
                "line " + std::to_string(record_line) + ": " + at.error().message);
        }
        CsvLabRow row{analyte.value(), value.value(),
                      std::string(canonical_lab_unit(analyte.value())), at.value()};
        LabResult validation{1, row.analyte, row.value_hundredths, row.unit, row.at};
        const Status valid = validate_lab_result(validation);
        if (!valid.ok()) {
            return Result<std::vector<CsvLabRow>>::err(
                valid.error().code,
                "line " + std::to_string(record_line) + ": " + valid.error().message);
        }
        rows.push_back(std::move(row));
    }
    if (!have_header) {
        return Result<std::vector<CsvLabRow>>::err(ErrorCode::invalid_argument,
                                                    "lab CSV is missing the header");
    }
    if (rows.empty()) {
        return Result<std::vector<CsvLabRow>>::err(
            ErrorCode::invalid_argument, "lab CSV must contain at least one data row");
    }
    return Result<std::vector<CsvLabRow>>::ok(std::move(rows));
}

}  // namespace hrt
