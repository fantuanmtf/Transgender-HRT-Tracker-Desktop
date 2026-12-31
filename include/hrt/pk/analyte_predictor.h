#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/pk/bateman.h"
#include "hrt/pk/params.h"

namespace hrt {

struct ResolvedDose {
    const DoseEvent* event{nullptr};
    const DrugSpec* drug{nullptr};
};

struct AnalyteFpLevel {
    Fp level{Fp::zero()};
    bool saturated{false};
};

inline Result<std::vector<ResolvedDose>> resolve_doses(
    std::span<const DoseEvent> events,
    std::span<const DrugSpec* const> catalog) {
    std::vector<ResolvedDose> resolved;
    resolved.reserve(events.size());
    for (const DoseEvent& event : events) {
        const auto valid = validate_dose_event(event);
        if (!valid.ok()) {
            return Result<std::vector<ResolvedDose>>::err(valid.error().code,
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
            return Result<std::vector<ResolvedDose>>::err(ErrorCode::not_found,
                                                          "unknown drug: " + event.drug_id);
        }
        const auto valid_params = validate_bateman_params(spec->params);
        if (!valid_params.ok()) {
            return Result<std::vector<ResolvedDose>>::err(valid_params.error().code,
                                                          valid_params.error().message);
        }
        if (!spec->has_forecast) {
            return Result<std::vector<ResolvedDose>>::err(
                ErrorCode::unsupported, "drug has no forecast model: " + event.drug_id);
        }
        resolved.push_back(ResolvedDose{&event, spec});
    }
    return Result<std::vector<ResolvedDose>>::ok(std::move(resolved));
}

inline Result<AnalyteFpLevel> predict_analyte_level(
    std::span<const ResolvedDose> doses,
    Analyte analyte,
    Instant at,
    Fp concentration_scale = Fp::one(),
    Fp ke_scale = Fp::one()) {
    if (concentration_scale <= Fp::zero()) {
        return Result<AnalyteFpLevel>::err(ErrorCode::invalid_argument,
                                           "concentration scale must be positive");
    }
    if (ke_scale <= Fp::zero()) {
        return Result<AnalyteFpLevel>::err(ErrorCode::invalid_argument,
                                           "ke scale must be positive");
    }
    Fp total = Fp::zero();
    bool saturated = false;
    for (const ResolvedDose& item : doses) {
        if (item.drug->analyte != analyte) continue;
        if (item.event->at.seconds > at.seconds) continue;
        const std::int64_t elapsed = at.seconds - item.event->at.seconds;
        BatemanParams params = item.drug->params;
        params.ke_per_second = sat_mul(params.ke_per_second, ke_scale);
        const auto level = bateman_level(params, item.event->dose_ug, elapsed);
        if (!level.ok()) {
            return Result<AnalyteFpLevel>::err(level.error().code, level.error().message);
        }
        if (level.value().raw == Fp::max().raw) saturated = true;
        total = sat_add(total, level.value());
        if (total.raw == Fp::max().raw) saturated = true;
    }
    const Fp scaled = sat_mul(total, concentration_scale);
    if (scaled.raw == Fp::max().raw &&
        (total.raw == Fp::max().raw || concentration_scale > Fp::one())) {
        saturated = true;
    }
    return Result<AnalyteFpLevel>::ok(AnalyteFpLevel{scaled, saturated});
}

}  // namespace hrt
