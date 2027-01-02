#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/lab_result.h"
#include "hrt/model/profile.h"
#include "hrt/pd/age_baseline.h"
#include "hrt/pd/binding.h"
#include "hrt/pd/dynamics.h"
#include "hrt/pk/analyte_predictor.h"

namespace hrt {

struct PdForecastRequest {
    Instant from{};
    Instant to{};
    Duration step{};
    std::size_t max_rows{10000};
};

struct PdRow {
    Instant at{};
    Fp shbg_nmol_l{Fp::zero()};
    Fp e2_free_pg_ml{Fp::zero()};
    Fp e2_bio_pg_ml{Fp::zero()};
    Fp t_total_pg_ml{Fp::zero()};
    Fp t_free_pg_ml{Fp::zero()};
    Fp t_bio_pg_ml{Fp::zero()};
};

struct PdOutcome {
    std::vector<PdRow> rows;
    bool age_extrapolated{false};
    bool baseline_from_profile{false};
};

namespace pd_forecast_detail {

inline Fp lab_hundredths_to_fp(std::int64_t hundredths) {
    return Fp::from_ratio(hundredths, 100);
}

struct SelectedLabs {
    bool has_shbg{false};
    Fp shbg_nmol_l{Fp::zero()};
    bool has_albumin{false};
    Fp albumin_g_dl{Fp::zero()};
};

inline Result<SelectedLabs> latest_binding_labs(std::span<const LabResult> labs,
                                                Instant at) {
    SelectedLabs selected;
    std::int64_t latest_shbg_at = -1;
    std::int64_t latest_shbg_id = 0;
    std::int64_t latest_alb_at = -1;
    std::int64_t latest_alb_id = 0;
    for (const LabResult& lab : labs) {
        if (lab.analyte != Analyte::shbg && lab.analyte != Analyte::albumin) continue;
        if (lab.at.seconds > at.seconds) continue;
        const Status valid = validate_lab_result(lab);
        if (!valid.ok()) {
            return Result<SelectedLabs>::err(valid.error().code, valid.error().message);
        }
        const std::int64_t id = lab.id > static_cast<std::uint64_t>(INT64_MAX)
            ? INT64_MAX
            : static_cast<std::int64_t>(lab.id);
        if (lab.analyte == Analyte::shbg) {
            if (lab.at.seconds > latest_shbg_at ||
                (lab.at.seconds == latest_shbg_at && id > latest_shbg_id)) {
                latest_shbg_at = lab.at.seconds;
                latest_shbg_id = id;
                selected.has_shbg = true;
                selected.shbg_nmol_l = lab_hundredths_to_fp(lab.value_hundredths);
            }
        } else {
            if (lab.at.seconds > latest_alb_at ||
                (lab.at.seconds == latest_alb_at && id > latest_alb_id)) {
                latest_alb_at = lab.at.seconds;
                latest_alb_id = id;
                selected.has_albumin = true;
                selected.albumin_g_dl = lab_hundredths_to_fp(lab.value_hundredths);
            }
        }
    }
    return Result<SelectedLabs>::ok(selected);
}

}  // namespace pd_forecast_detail

// Fixed-point PD overlay. Endogenous T baseline comes from profile override or
// the Khairullah 2014 age curve. rho scales E2 input to HPG/SHBG induction;
// aa scales endogenous T (used by latent PD calibration; both default to 1).
inline Result<PdOutcome> build_pd_forecast(
    const Profile& profile,
    std::span<const DoseEvent> events,
    std::span<const LabResult> labs,
    std::span<const DrugSpec* const> catalog,
    const PdForecastRequest& request,
    Fp rho = Fp::one(),
    Fp aa = Fp::one()) {
    if (request.from.seconds < kMinInstantSeconds ||
        request.to.seconds > kMaxInstantSeconds) {
        return Result<PdOutcome>::err(ErrorCode::out_of_range,
                                      "forecast time outside range");
    }
    if (request.from.seconds > request.to.seconds) {
        return Result<PdOutcome>::err(ErrorCode::invalid_argument,
                                      "from must not be after to");
    }
    if (request.step.seconds <= 0) {
        return Result<PdOutcome>::err(ErrorCode::invalid_argument,
                                      "step must be positive");
    }
    if (request.max_rows == 0) {
        return Result<PdOutcome>::err(ErrorCode::out_of_range,
                                      "max_rows must be positive");
    }
    if (rho <= Fp::zero() || aa <= Fp::zero()) {
        return Result<PdOutcome>::err(ErrorCode::invalid_argument,
                                      "rho and aa must be positive");
    }
    const std::int64_t span = request.to.seconds - request.from.seconds;
    const std::int64_t intervals = span / request.step.seconds;
    if (static_cast<std::uint64_t>(intervals) >
        static_cast<std::uint64_t>(request.max_rows - 1)) {
        return Result<PdOutcome>::err(ErrorCode::out_of_range,
                                      "forecast exceeds max_rows");
    }
    const std::size_t row_count = static_cast<std::size_t>(intervals) + 1;
    const Status profile_valid = validate_profile(profile);
    if (!profile_valid.ok()) {
        return Result<PdOutcome>::err(profile_valid.error().code,
                                      profile_valid.error().message);
    }
    const auto resolved_result = resolve_doses(events, catalog);
    if (!resolved_result.ok()) {
        return Result<PdOutcome>::err(resolved_result.error().code,
                                      resolved_result.error().message);
    }
    const std::vector<ResolvedDose>& resolved = resolved_result.value();

    std::vector<ResolvedDose> oral_estradiol;
    std::vector<ResolvedDose> parenteral_estradiol;
    oral_estradiol.reserve(resolved.size());
    parenteral_estradiol.reserve(resolved.size());
    bool has_prior_estradiol_dose = false;
    std::int64_t earliest_prior_estradiol = 0;
    for (const ResolvedDose& item : resolved) {
        if (!item.drug->params.has_value() || !item.drug->analyte.has_value()) continue;
        if (*item.drug->analyte != Analyte::estradiol) continue;
        if (item.drug->route == Route::oral) {
            oral_estradiol.push_back(item);
        } else {
            parenteral_estradiol.push_back(item);
        }
        if (item.event->at.seconds <= request.from.seconds) {
            if (!has_prior_estradiol_dose ||
                item.event->at.seconds < earliest_prior_estradiol) {
                has_prior_estradiol_dose = true;
                earliest_prior_estradiol = item.event->at.seconds;
            }
        }
    }

    PdOutcome outcome;
    const AgeTestosteroneBaseline age_baseline =
        age_testosterone_baseline(profile.age_years);
    Fp baseline = age_baseline.testosterone_pg_ml;
    if (profile.baseline_testosterone_pg_ml != 0) {
        baseline = pd_forecast_detail::lab_hundredths_to_fp(
            profile.baseline_testosterone_pg_ml);
        outcome.baseline_from_profile = true;
    } else {
        outcome.age_extrapolated = age_baseline.age_extrapolated;
    }

    constexpr std::int64_t kWarmupSeconds = 30 * 24 * 3600;
    std::int64_t t0 = request.from.seconds;
    if (has_prior_estradiol_dose) {
        std::int64_t lower = request.from.seconds - kWarmupSeconds;
        if (lower < kMinInstantSeconds) lower = kMinInstantSeconds;
        t0 = earliest_prior_estradiol > lower ? earliest_prior_estradiol : lower;
        if (t0 > request.from.seconds) t0 = request.from.seconds;
    }

    Fp hpg_r = Fp::one();
    Fp shbg = Fp::from_int(40);
    std::int64_t cursor = t0;

    const auto predict_estradiol = [&](Instant at) -> Result<Fp> {
        const auto level =
            predict_analyte_level(resolved, Analyte::estradiol, at);
        if (!level.ok()) return Result<Fp>::err(level.error().code, level.error().message);
        return Result<Fp>::ok(level.value().level);
    };
    const auto predict_testosterone = [&](Instant at) -> Result<Fp> {
        const auto level =
            predict_analyte_level(resolved, Analyte::testosterone, at);
        if (!level.ok()) return Result<Fp>::err(level.error().code, level.error().message);
        return Result<Fp>::ok(level.value().level);
    };
    const auto predict_routes = [&](Instant at) -> Result<ShbgRouteConcentrations> {
        const auto oral = predict_analyte_level(oral_estradiol, Analyte::estradiol, at);
        if (!oral.ok()) return Result<ShbgRouteConcentrations>::err(
            oral.error().code, oral.error().message);
        const auto parenteral =
            predict_analyte_level(parenteral_estradiol, Analyte::estradiol, at);
        if (!parenteral.ok()) return Result<ShbgRouteConcentrations>::err(
            parenteral.error().code, parenteral.error().message);
        return Result<ShbgRouteConcentrations>::ok(ShbgRouteConcentrations{
            sat_mul(oral.value().level, rho),
            sat_mul(parenteral.value().level, rho)});
    };
    const auto endogenous_t = [&](Fp r) {
        Fp base = profile.gonadectomy == Gonadectomy::gonadectomy
            ? kGonadectomyTestosteroneFloorPgMl
            : sat_mul(baseline, r);
        return sat_mul(base, aa);
    };

    const auto advance_to = [&](std::int64_t target) -> Status {
        while (cursor < target) {
            std::int64_t end = cursor + 3600;
            if (end > target) end = target;
            const std::int64_t dt = end - cursor;
            const Instant start{cursor};
            const auto e2 = predict_estradiol(start);
            if (!e2.ok()) return Status::err(e2.error().code, e2.error().message);
            const auto t_exo = predict_testosterone(start);
            if (!t_exo.ok()) return Status::err(t_exo.error().code, t_exo.error().message);
            const auto routes = predict_routes(start);
            if (!routes.ok()) return Status::err(routes.error().code, routes.error().message);
            const Fp effective_e2 = sat_mul(e2.value(), rho);
            const Fp total_t_start = sat_add(t_exo.value(), endogenous_t(hpg_r));
            hpg_r = step_hpg(hpg_r, effective_e2, dt);
            const Fp s_target = shbg_target(routes.value(), total_t_start);
            shbg = step_shbg(shbg, s_target, dt);
            cursor = end;
        }
        return Status::ok(std::monostate{});
    };

    outcome.rows.reserve(row_count);
    for (std::size_t i = 0; i < row_count; ++i) {
        const std::int64_t at_seconds =
            request.from.seconds + static_cast<std::int64_t>(i) * request.step.seconds;
        const Status advanced = advance_to(at_seconds);
        if (!advanced.ok()) {
            return Result<PdOutcome>::err(advanced.error().code, advanced.error().message);
        }
        const Instant at{at_seconds};
        const auto e2 = predict_estradiol(at);
        if (!e2.ok()) return Result<PdOutcome>::err(e2.error().code, e2.error().message);
        const auto t_exo = predict_testosterone(at);
        if (!t_exo.ok()) return Result<PdOutcome>::err(t_exo.error().code, t_exo.error().message);
        const Fp total_t = sat_add(t_exo.value(), endogenous_t(hpg_r));
        const auto selected = pd_forecast_detail::latest_binding_labs(labs, at);
        if (!selected.ok()) {
            return Result<PdOutcome>::err(selected.error().code, selected.error().message);
        }
        const Fp binding_shbg =
            selected.value().has_shbg ? selected.value().shbg_nmol_l : shbg;
        const Fp albumin_g_dl =
            selected.value().has_albumin ? selected.value().albumin_g_dl
                                         : Fp::from_ratio(43, 10);
        const Fp albumin_g_l = sat_mul(albumin_g_dl, Fp::from_int(10));
        const auto e2_bio = free_bioavailable_e2(e2.value(), binding_shbg, albumin_g_l);
        if (!e2_bio.ok()) {
            return Result<PdOutcome>::err(e2_bio.error().code, e2_bio.error().message);
        }
        const auto t_bio = free_bioavailable_t(total_t, binding_shbg, albumin_g_dl);
        if (!t_bio.ok()) {
            return Result<PdOutcome>::err(t_bio.error().code, t_bio.error().message);
        }
        PdRow row;
        row.at = at;
        row.shbg_nmol_l = shbg;
        row.e2_free_pg_ml = e2_bio.value().free_pg_ml;
        row.e2_bio_pg_ml = e2_bio.value().bioavailable_pg_ml;
        row.t_total_pg_ml = total_t;
        row.t_free_pg_ml = t_bio.value().free_pg_ml;
        row.t_bio_pg_ml = t_bio.value().bioavailable_pg_ml;
        outcome.rows.push_back(std::move(row));
    }
    return Result<PdOutcome>::ok(std::move(outcome));
}

}  // namespace hrt
