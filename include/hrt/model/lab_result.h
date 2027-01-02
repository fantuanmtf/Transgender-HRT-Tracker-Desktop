#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "hrt/base/decimal.h"
#include "hrt/base/decimal_format.h"
#include "hrt/base/pgml.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"

namespace hrt {

inline constexpr std::int64_t kMaxLabHundredths = kPgMlSaturatedHundredths - 1;

struct LabResult {
    std::uint64_t id{0};
    Analyte analyte{Analyte::estradiol};
    std::int64_t value_hundredths{0};
    std::string unit;
    Instant at{};

    bool operator==(const LabResult&) const = default;
};

inline std::string_view canonical_lab_unit(Analyte analyte) noexcept {
    switch (analyte) {
        case Analyte::estradiol:
        case Analyte::testosterone: return "pg/mL";
        case Analyte::progesterone:
        case Analyte::prolactin: return "ng/mL";
        case Analyte::lh:
        case Analyte::fsh: return "mIU/mL";
        case Analyte::shbg: return "nmol/L";
        case Analyte::albumin: return "g/dL";
    }
    return "";
}

namespace lab_detail {

inline char ascii_lower(char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}

inline std::string lower_ascii(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char ch : text) out.push_back(ascii_lower(ch));
    return out;
}

inline bool known_analyte(Analyte analyte) noexcept {
    switch (analyte) {
        case Analyte::estradiol:
        case Analyte::testosterone:
        case Analyte::progesterone:
        case Analyte::prolactin:
        case Analyte::lh:
        case Analyte::fsh:
        case Analyte::shbg:
        case Analyte::albumin: return true;
    }
    return false;
}

}  // namespace lab_detail

inline Result<std::int64_t> parse_lab_value(
    Analyte analyte, std::string_view value_text, std::string_view unit) {
    const std::string lowered = lab_detail::lower_ascii(unit);
    std::uint32_t decimals = 0;
    switch (analyte) {
        case Analyte::estradiol:
            if (lowered != "pg/ml") {
                return Result<std::int64_t>::err(
                    ErrorCode::invalid_argument, "unsupported unit for estradiol: " + std::string(unit));
            }
            decimals = 2;
            break;
        case Analyte::testosterone:
            if (lowered == "pg/ml") {
                decimals = 2;
            } else if (lowered == "ng/dl") {
                decimals = 3;
            } else if (lowered == "ng/ml") {
                decimals = 5;
            } else {
                return Result<std::int64_t>::err(
                    ErrorCode::invalid_argument, "unsupported unit for testosterone: " + std::string(unit));
            }
            break;
        case Analyte::progesterone:
        case Analyte::prolactin:
            if (lowered != "ng/ml") {
                return Result<std::int64_t>::err(
                    ErrorCode::invalid_argument,
                    "unsupported unit for " + std::string(to_string(analyte)) + ": " + std::string(unit));
            }
            decimals = 2;
            break;
        case Analyte::lh:
        case Analyte::fsh:
            if (lowered != "miu/ml") {
                return Result<std::int64_t>::err(
                    ErrorCode::invalid_argument,
                    "unsupported unit for " + std::string(to_string(analyte)) + ": " + std::string(unit));
            }
            decimals = 2;
            break;
        case Analyte::shbg:
            if (lowered != "nmol/l") {
                return Result<std::int64_t>::err(
                    ErrorCode::invalid_argument,
                    "unsupported unit for shbg: " + std::string(unit));
            }
            decimals = 2;
            break;
        case Analyte::albumin: {
            if (lowered == "g/dl") {
                decimals = 2;
                break;
            }
            if (lowered == "g/l") {
                const auto parsed = parse_scaled_decimal(
                    value_text, 2,
                    static_cast<std::uint64_t>(kMaxLabHundredths) * 10ULL);
                if (!parsed.ok()) {
                    return Result<std::int64_t>::err(parsed.error().code, parsed.error().message);
                }
                if (parsed.value() % 10 != 0) {
                    return Result<std::int64_t>::err(
                        ErrorCode::invalid_argument,
                        "albumin g/L value has more precision than 0.01 g/dL");
                }
                return Result<std::int64_t>::ok(
                    static_cast<std::int64_t>(parsed.value() / 10));
            }
            return Result<std::int64_t>::err(
                ErrorCode::invalid_argument,
                "unsupported unit for albumin: " + std::string(unit));
        }
        default:
            return Result<std::int64_t>::err(ErrorCode::invalid_argument, "unknown analyte");
    }

    const auto parsed = parse_scaled_decimal(
        value_text, decimals, static_cast<std::uint64_t>(kMaxLabHundredths));
    if (!parsed.ok()) {
        return Result<std::int64_t>::err(parsed.error().code, parsed.error().message);
    }
    return Result<std::int64_t>::ok(static_cast<std::int64_t>(parsed.value()));
}

inline Status validate_lab_result(const LabResult& lab) {
    if (lab.id == 0) return Status::err(ErrorCode::invalid_argument, "lab id must be at least 1");
    if (!lab_detail::known_analyte(lab.analyte)) {
        return Status::err(ErrorCode::invalid_argument, "unknown analyte");
    }
    if (lab.value_hundredths < 0) {
        return Status::err(ErrorCode::invalid_argument, "lab value must not be negative");
    }
    if (lab.value_hundredths > kMaxLabHundredths) {
        return Status::err(ErrorCode::out_of_range, "lab value exceeds the supported range");
    }
    if (lab.unit != canonical_lab_unit(lab.analyte)) {
        return Status::err(ErrorCode::invalid_argument, "lab unit must be the canonical unit");
    }
    if (lab.at.seconds < kMinInstantSeconds || lab.at.seconds > kMaxInstantSeconds) {
        return Status::err(ErrorCode::out_of_range, "lab time is outside the supported range");
    }
    return Status::ok(std::monostate{});
}

inline std::string format_lab_value(const LabResult& lab) {
    return format_scaled_decimal(lab.value_hundredths, 2) + " " + lab.unit;
}

}  // namespace hrt
