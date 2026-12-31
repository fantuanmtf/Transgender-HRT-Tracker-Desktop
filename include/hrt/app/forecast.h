#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/pgml.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/pk/bateman.h"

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

    struct ResolvedEvent {
        const DoseEvent* event;
        const DrugSpec* spec;
    };
    std::vector<ResolvedEvent> resolved;
    resolved.reserve(events.size());
    for (const DoseEvent& event : events) {
        const auto valid = validate_dose_event(event);
        if (!valid.ok()) {
            return Result<std::vector<ForecastRow>>::err(valid.error().code,
                                                         valid.error().message);
        }
        const DrugSpec* spec = nullptr;
        for (const DrugSpec* candidate : catalog) {
            if (candidate != nullptr && candidate->id == event.drug_id) {
                spec = candidate;
                break;
            }
        }
        if (spec == nullptr) {
            return Result<std::vector<ForecastRow>>::err(ErrorCode::not_found,
                                                         "unknown drug: " + event.drug_id);
        }
        const auto valid_params = validate_bateman_params(spec->params);
        if (!valid_params.ok()) {
            return Result<std::vector<ForecastRow>>::err(valid_params.error().code,
                                                         valid_params.error().message);
        }
        if (!spec->has_forecast) {
            return Result<std::vector<ForecastRow>>::err(
                ErrorCode::unsupported, "drug has no forecast model: " + event.drug_id);
        }
        resolved.push_back(ResolvedEvent{&event, spec});
    }

    std::vector<ForecastRow> rows;
    rows.reserve(row_count);
    for (std::size_t i = 0; i < row_count; ++i) {
        const std::int64_t at =
            request.from.seconds + static_cast<std::int64_t>(i) * request.step.seconds;
        std::array<Fp, 2> totals{Fp::zero(), Fp::zero()};
        std::array<bool, 2> saturated{false, false};
        for (const ResolvedEvent& item : resolved) {
            if (item.event->at.seconds > at) continue;
            const std::int64_t elapsed = at - item.event->at.seconds;
            const auto level =
                bateman_level(item.spec->params, item.event->dose_ug, elapsed);
            if (!level.ok()) {
                return Result<std::vector<ForecastRow>>::err(level.error().code,
                                                             level.error().message);
            }
            const std::size_t index =
                item.spec->analyte == Analyte::estradiol ? 0U : 1U;
            if (level.value().raw == Fp::max().raw) saturated[index] = true;
            totals[index] = sat_add(totals[index], level.value());
            if (totals[index].raw == Fp::max().raw) saturated[index] = true;
        }
        ForecastRow row;
        row.at = Instant{at};
        row.levels.reserve(2);
        row.levels.push_back(
            AnalyteLevel{Analyte::estradiol,
                         pgml_from_fp(totals[0], saturated[0])});
        row.levels.push_back(
            AnalyteLevel{Analyte::testosterone,
                         pgml_from_fp(totals[1], saturated[1])});
        rows.push_back(std::move(row));
    }
    return Result<std::vector<ForecastRow>>::ok(std::move(rows));
}

}  // namespace hrt
