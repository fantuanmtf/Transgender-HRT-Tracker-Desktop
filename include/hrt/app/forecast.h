#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hrt/base/pgml.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/pk/analyte_predictor.h"

namespace hrt {

struct ForecastRequest {
    Instant from{};
    Instant to{};
    Duration step{};
    std::size_t max_rows{10000};
};

struct AnalyteLevel {
    Analyte analyte;
    PgMl value;  // value.capped = numeric saturation
};

struct ForecastRow {
    Instant at;
    std::vector<AnalyteLevel> levels;  // estradiol then testosterone in 0.0.1
};

inline Result<std::vector<ForecastRow>> build_forecast(
    const std::vector<DoseEvent>& events,
    std::span<const DrugSpec* const> catalog,
    const ForecastRequest& request) {
    if (request.from.seconds < kMinInstantSeconds ||
        request.to.seconds > kMaxInstantSeconds) {
        return Result<std::vector<ForecastRow>>::err(ErrorCode::out_of_range,
                                                     "forecast time outside range");
    }
    if (request.from.seconds > request.to.seconds) {
        return Result<std::vector<ForecastRow>>::err(ErrorCode::invalid_argument,
                                                     "from must not be after to");
    }
    if (request.step.seconds <= 0) {
        return Result<std::vector<ForecastRow>>::err(ErrorCode::invalid_argument,
                                                     "step must be positive");
    }
    if (request.max_rows == 0) {
        return Result<std::vector<ForecastRow>>::err(ErrorCode::out_of_range,
                                                     "max_rows must be positive");
    }
    const std::int64_t span = request.to.seconds - request.from.seconds;
    const std::int64_t intervals = span / request.step.seconds;
    if (static_cast<std::uint64_t>(intervals) >
        static_cast<std::uint64_t>(request.max_rows - 1)) {
        return Result<std::vector<ForecastRow>>::err(ErrorCode::out_of_range,
                                                     "forecast exceeds max_rows");
    }
    const std::size_t row_count = static_cast<std::size_t>(intervals) + 1;

    const auto resolved = resolve_doses(events, catalog);
    if (!resolved.ok()) {
        return Result<std::vector<ForecastRow>>::err(resolved.error().code,
                                                     resolved.error().message);
    }

    std::vector<ForecastRow> rows;
    rows.reserve(row_count);
    for (std::size_t i = 0; i < row_count; ++i) {
        const std::int64_t at =
            request.from.seconds + static_cast<std::int64_t>(i) * request.step.seconds;
        const auto estradiol = predict_analyte_level(
            resolved.value(), Analyte::estradiol, Instant{at});
        if (!estradiol.ok()) {
            return Result<std::vector<ForecastRow>>::err(estradiol.error().code,
                                                         estradiol.error().message);
        }
        const auto testosterone = predict_analyte_level(
            resolved.value(), Analyte::testosterone, Instant{at});
        if (!testosterone.ok()) {
            return Result<std::vector<ForecastRow>>::err(testosterone.error().code,
                                                         testosterone.error().message);
        }
        ForecastRow row;
        row.at = Instant{at};
        row.levels.reserve(2);
        row.levels.push_back(
            AnalyteLevel{Analyte::estradiol,
                         pgml_from_fp(estradiol.value().level,
                                      estradiol.value().saturated)});
        row.levels.push_back(
            AnalyteLevel{Analyte::testosterone,
                         pgml_from_fp(testosterone.value().level,
                                      testosterone.value().saturated)});
        rows.push_back(std::move(row));
    }
    return Result<std::vector<ForecastRow>>::ok(std::move(rows));
}

}  // namespace hrt
