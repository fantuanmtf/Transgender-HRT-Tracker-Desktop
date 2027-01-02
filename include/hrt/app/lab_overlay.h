#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "hrt/base/pgml.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/lab_result.h"
#include "hrt/pk/analyte_predictor.h"

namespace hrt {

struct LabOverlayRow {
    Instant at{};
    std::uint64_t lab_id{0};
    Analyte analyte{Analyte::estradiol};
    PgMl measured{};
    PgMl prior_model{};
};

inline Result<std::vector<LabOverlayRow>> build_lab_overlay(
    std::span<const DoseEvent> events,
    std::span<const DrugSpec* const> catalog,
    std::span<const LabResult> labs,
    Instant from,
    Instant to) {
    if (from.seconds < kMinInstantSeconds || to.seconds > kMaxInstantSeconds) {
        return Result<std::vector<LabOverlayRow>>::err(ErrorCode::out_of_range,
                                                       "overlay time outside range");
    }
    if (from.seconds > to.seconds) {
        return Result<std::vector<LabOverlayRow>>::err(ErrorCode::invalid_argument,
                                                       "from must not be after to");
    }
    const auto resolved = resolve_doses(events, catalog);
    if (!resolved.ok()) {
        return Result<std::vector<LabOverlayRow>>::err(resolved.error().code,
                                                       resolved.error().message);
    }
    std::vector<const LabResult*> selected;
    for (const LabResult& lab : labs) {
        if (!is_modeled_analyte(lab.analyte)) continue;
        if (lab.at.seconds < from.seconds || lab.at.seconds > to.seconds) continue;
        selected.push_back(&lab);
    }
    std::sort(selected.begin(), selected.end(), [](const LabResult* left, const LabResult* right) {
        if (left->at.seconds != right->at.seconds) return left->at.seconds < right->at.seconds;
        return left->id < right->id;
    });
    std::vector<LabOverlayRow> rows;
    rows.reserve(selected.size());
    for (const LabResult* lab : selected) {
        const auto prediction = predict_analyte_level(resolved.value(), lab->analyte, lab->at);
        if (!prediction.ok()) {
            return Result<std::vector<LabOverlayRow>>::err(prediction.error().code,
                                                           prediction.error().message);
        }
        rows.push_back(LabOverlayRow{
            lab->at,
            lab->id,
            lab->analyte,
            PgMl{lab->value_hundredths, false},
            pgml_from_fp(prediction.value().level, prediction.value().saturated),
        });
    }
    return Result<std::vector<LabOverlayRow>>::ok(std::move(rows));
}

}  // namespace hrt
