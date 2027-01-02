#pragma once

#include <cstdint>
#include <limits>
#include <string_view>

#include "hrt/base/decimal.h"
#include "hrt/base/fp.h"
#include "hrt/base/result.h"
#include "hrt/drugs/common/drug_spec.h"

namespace hrt {

// Converts grams of a product-specific gel (3 decimal places) to a whole
// number of micrograms of hormone. No rounding: a non-whole microgram rejects.
inline Result<std::int64_t> gel_dose_ug_from_grams(const DrugSpec& drug,
                                                   std::string_view grams_text) {
    if (!is_gel_dose(drug) || drug.ug_per_gel_gram <= 0) {
        return Result<std::int64_t>::err(ErrorCode::invalid_argument,
                                         "drug does not accept gel grams");
    }
    const auto grams = parse_scaled_decimal(
        grams_text, 3,
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));
    if (!grams.ok()) {
        return Result<std::int64_t>::err(grams.error().code, grams.error().message);
    }
    if (grams.value() == 0) {
        return Result<std::int64_t>::err(ErrorCode::invalid_argument,
                                         "dose must be greater than 0");
    }
    const i128 product = static_cast<i128>(grams.value()) *
                         static_cast<i128>(drug.ug_per_gel_gram);
    if (product % 1000 != 0) {
        return Result<std::int64_t>::err(
            ErrorCode::invalid_argument,
            "gel dose must convert to a whole number of micrograms");
    }
    const i128 dose_ug = product / 1000;
    if (dose_ug > static_cast<i128>(std::numeric_limits<std::int64_t>::max())) {
        return Result<std::int64_t>::err(ErrorCode::out_of_range, "dose is out of range");
    }
    return Result<std::int64_t>::ok(static_cast<std::int64_t>(dose_ug));
}

// Returns grams * 1000 (three decimal places of grams) for a stored dose.
inline Result<std::uint64_t> gel_milli_grams_from_ug(const DrugSpec& drug,
                                                      std::int64_t dose_ug) {
    if (!is_gel_dose(drug) || drug.ug_per_gel_gram <= 0 || dose_ug < 0) {
        return Result<std::uint64_t>::err(ErrorCode::invalid_argument,
                                          "drug does not accept gel grams");
    }
    const i128 product = static_cast<i128>(dose_ug) * 1000;
    if (product % static_cast<i128>(drug.ug_per_gel_gram) != 0) {
        return Result<std::uint64_t>::err(ErrorCode::invalid_argument,
                                          "stored dose is not an exact gel amount");
    }
    const i128 milli = product / static_cast<i128>(drug.ug_per_gel_gram);
    if (milli > static_cast<i128>(std::numeric_limits<std::uint64_t>::max())) {
        return Result<std::uint64_t>::err(ErrorCode::out_of_range, "gel amount is out of range");
    }
    return Result<std::uint64_t>::ok(static_cast<std::uint64_t>(milli));
}

}  // namespace hrt
