#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/lab_result.h"
#include "hrt/model/profile.h"
#include "hrt/pd/pd_forecast.h"

namespace hrt {

struct PdCalibrationOptions {
    Fp rho{Fp::one()};
    Fp aa{Fp::one()};
    Fp ke_scale{Fp::one()};
    Fp t_scale{Fp::one()};
    bool has_aa_start{false};
    Instant aa_start{};
};

// Evaluates the fixed-point PD model at arbitrary output times (sorted
// non-decreasing internally) using the same warm-up and hourly internal grid
// as build_pd_forecast. Used for calibration curves/predictions; defaults
// reproduce the population PD model when all scale options are one.
inline Result<std::vector<PdRow>> build_pd_rows_at_times(
    const Profile& profile, std::span<const DoseEvent> events,
    std::span<const LabResult> labs, std::span<const DrugSpec* const> catalog,
    std::span<const Instant> requested_times, Instant anchor,
    const PdCalibrationOptions& options = {}) {
    if (requested_times.empty()) {
        return Result<std::vector<PdRow>>::ok({});
    }
    for (const Instant at : requested_times) {
        if (at.seconds < kMinInstantSeconds || at.seconds > kMaxInstantSeconds) {
            return Result<std::vector<PdRow>>::err(ErrorCode::out_of_range,
                                                   "forecast time outside range");
        }
    }
    if (anchor.seconds < kMinInstantSeconds || anchor.seconds > kMaxInstantSeconds) {
        return Result<std::vector<PdRow>>::err(ErrorCode::out_of_range,
                                               "forecast time outside range");
    }
    if (options.rho.raw <= 0 || options.aa.raw <= 0 ||
        options.ke_scale.raw <= 0 || options.t_scale.raw <= 0) {
        return Result<std::vector<PdRow>>::err(ErrorCode::invalid_argument,
                                               "rho, aa, and scales must be positive");
    }
    const Status profile_status = validate_profile(profile);
    if (!profile_status.ok()) {
        return Result<std::vector<PdRow>>::err(profile_status.error().code,
                                               profile_status.error().message);
    }
    const auto resolved = resolve_doses(events, catalog);
    if (!resolved.ok()) {
        return Result<std::vector<PdRow>>::err(resolved.error().code,
                                               resolved.error().message);
    }

    std::vector<ResolvedDose> oral_estradiol;
    std::vector<ResolvedDose> parenteral_estradiol;
    bool has_prior_estradiol_dose = false;
    std::int64_t earliest_prior_estradiol = kMinInstantSeconds;
    for (const ResolvedDose& item : resolved.value()) {
        if (item.drug->analyte.has_value() &&
            *item.drug->analyte == Analyte::estradiol &&
            item.drug->params.has_value()) {
            if (item.drug->route == Route::oral) {
                oral_estradiol.push_back(item);
            } else {
                parenteral_estradiol.push_back(item);
            }
            if (item.event->at.seconds <= anchor.seconds) {
                if (!has_prior_estradiol_dose ||
                    item.event->at.seconds < earliest_prior_estradiol) {
                    earliest_prior_estradiol = item.event->at.seconds;
                    has_prior_estradiol_dose = true;
                }
            }
        }
    }

    const auto age_baseline = age_testosterone_baseline(profile.age_years);
    const bool baseline_from_profile = profile.baseline_testosterone_pg_ml != 0;
    const Fp baseline = baseline_from_profile
                            ? pd_forecast_detail::lab_hundredths_to_fp(
                                  profile.baseline_testosterone_pg_ml)
                            : age_baseline.testosterone_pg_ml;
    constexpr std::int64_t kWarmupSeconds = 30LL * 24LL * 60LL * 60LL;
    std::int64_t t0 = anchor.seconds;
    if (has_prior_estradiol_dose) {
        const std::int64_t lower = std::max<std::int64_t>(
            anchor.seconds - kWarmupSeconds, kMinInstantSeconds);
        t0 = std::min<std::int64_t>(
            anchor.seconds, std::max(earliest_prior_estradiol, lower));
    }

    std::int64_t grid_cursor = t0;
    Fp grid_hpg_r = Fp::one();
    Fp grid_shbg = Fp::from_int(40);

    auto predict_estradiol = [&resolved](Instant at) {
        return predict_analyte_level(resolved.value(), Analyte::estradiol, at);
    };
    auto predict_testosterone = [&resolved, &options](Instant at) {
        return predict_analyte_level(resolved.value(), Analyte::testosterone, at,
                                     Fp::one(), options.ke_scale);
    };
    auto predict_routes = [&resolved, &options, &oral_estradiol, &parenteral_estradiol](Instant at)
        -> Result<ShbgRouteConcentrations> {
        const auto oral = predict_analyte_level(oral_estradiol, Analyte::estradiol, at);
        if (!oral.ok()) return Result<ShbgRouteConcentrations>::err(oral.error().code, oral.error().message);
        const auto parenteral = predict_analyte_level(
            parenteral_estradiol, Analyte::estradiol, at);
        if (!parenteral.ok()) return Result<ShbgRouteConcentrations>::err(
            parenteral.error().code, parenteral.error().message);
        return Result<ShbgRouteConcentrations>::ok(
            ShbgRouteConcentrations{sat_mul(oral.value().level, options.rho),
                                    sat_mul(parenteral.value().level, options.rho)});
    };
    auto endogenous_t = [&profile, &baseline, &options](std::int64_t at_seconds,
                                                        Fp r) -> Fp {
        const Fp base = profile.gonadectomy == Gonadectomy::gonadectomy
                            ? kGonadectomyTestosteroneFloorPgMl
                            : sat_mul(baseline, r);
        if (options.has_aa_start && at_seconds < options.aa_start.seconds) {
            return base;
        }
        return sat_mul(base, options.aa);
    };

    auto step_state = [&](Fp& r, Fp& s_value, std::int64_t start_seconds,
                          std::int64_t dt) -> Status {
        const Instant start{start_seconds};
        const auto e2 = predict_estradiol(start);
        if (!e2.ok()) return Status::err(e2.error().code, e2.error().message);
        const auto t_exo = predict_testosterone(start);
        if (!t_exo.ok()) return Status::err(t_exo.error().code, t_exo.error().message);
        const auto routes = predict_routes(start);
        if (!routes.ok()) return Status::err(routes.error().code, routes.error().message);
        const Fp effective_e2 = sat_mul(e2.value().level, options.rho);
        const Fp total_t_start =
            sat_add(t_exo.value().level, endogenous_t(start_seconds, r));
        r = step_hpg(r, effective_e2, dt);
        const Fp target_s = shbg_target(routes.value(), total_t_start);
        s_value = step_shbg(s_value, target_s, dt);
        return Status::ok(std::monostate{});
    };
    auto state_at = [&](std::int64_t target, Fp& out_r, Fp& out_s) -> Status {
        while (grid_cursor + 3600 <= target) {
            const Status advanced = step_state(grid_hpg_r, grid_shbg, grid_cursor, 3600);
            if (!advanced.ok()) return advanced;
            grid_cursor += 3600;
        }
        out_r = grid_hpg_r;
        out_s = grid_shbg;
        if (target > grid_cursor) {
            return step_state(out_r, out_s, grid_cursor, target - grid_cursor);
        }
        return Status::ok(std::monostate{});
    };

    std::vector<std::size_t> order(requested_times.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return requested_times[a].seconds < requested_times[b].seconds;
    });

    std::vector<PdRow> rows(requested_times.size());
    for (const std::size_t index : order) {
        const Instant at = requested_times[index];
        Fp hpg_r = Fp::one();
        Fp shbg = Fp::from_int(40);
        const Status advanced = state_at(at.seconds, hpg_r, shbg);
        if (!advanced.ok()) {
            return Result<std::vector<PdRow>>::err(advanced.error().code,
                                                   advanced.error().message);
        }
        const auto e2 = predict_estradiol(at);
        if (!e2.ok()) {
            return Result<std::vector<PdRow>>::err(e2.error().code, e2.error().message);
        }
        const auto t_exo = predict_testosterone(at);
        if (!t_exo.ok()) {
            return Result<std::vector<PdRow>>::err(t_exo.error().code, t_exo.error().message);
        }
        const Fp total_t_scaled = sat_mul(
            sat_add(t_exo.value().level, endogenous_t(at.seconds, hpg_r)),
            options.t_scale);
        const auto selected = pd_forecast_detail::latest_binding_labs(labs, at);
        if (!selected.ok()) {
            return Result<std::vector<PdRow>>::err(selected.error().code,
                                                   selected.error().message);
        }
        const pd_forecast_detail::SelectedLabs& labs_at = selected.value();
        const Fp binding_shbg = labs_at.has_shbg ? labs_at.shbg_nmol_l : shbg;
        const Fp albumin_g_dl = labs_at.has_albumin
                                    ? labs_at.albumin_g_dl
                                    : Fp::from_ratio(43, 10);
        const Fp albumin_g_l = sat_mul(albumin_g_dl, Fp::from_int(10));
        const auto e2_bio = free_bioavailable_e2(e2.value().level, binding_shbg,
                                                 albumin_g_l);
        if (!e2_bio.ok()) {
            return Result<std::vector<PdRow>>::err(e2_bio.error().code,
                                                   e2_bio.error().message);
        }
        const auto t_bio = free_bioavailable_t(total_t_scaled, binding_shbg,
                                               albumin_g_dl);
        if (!t_bio.ok()) {
            return Result<std::vector<PdRow>>::err(t_bio.error().code,
                                                   t_bio.error().message);
        }
        PdRow row;
        row.at = at;
        row.shbg_nmol_l = shbg;
        row.e2_free_pg_ml = e2_bio.value().free_pg_ml;
        row.e2_bio_pg_ml = e2_bio.value().bioavailable_pg_ml;
        row.t_total_pg_ml = total_t_scaled;
        row.t_free_pg_ml = t_bio.value().free_pg_ml;
        row.t_bio_pg_ml = t_bio.value().bioavailable_pg_ml;
        rows[index] = row;
    }
    return Result<std::vector<PdRow>>::ok(std::move(rows));
}

}  // namespace hrt
