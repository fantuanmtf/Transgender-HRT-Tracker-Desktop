#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hrt/app/calibration_methods.h"
#include "hrt/app/forecast.h"
#include "hrt/base/decimal_format.h"
#include "hrt/base/fp.h"
#include "hrt/base/pgml.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/infer/checks.h"
#include "hrt/infer/outcome_helpers.h"
#include "hrt/infer/predict.h"
#include "hrt/infer/report.h"
#include "hrt/infer/run.h"
#include "hrt/model/lab_result.h"
#include "hrt/model/profile.h"
#include "hrt/pd/pd_times.h"
#include "hrt/pk/analyte_predictor.h"
#include "hrt/store/vault.h"

namespace hrt::calibration_infer_detail {

inline PgMl pgml_from_pd_level(Fp level) {
    return pgml_from_fp(level, level.raw == Fp::max().raw);
}

inline Fp corrected_level(Fp level, Fp correction, bool already_saturated) {
    const Fp scaled = sat_mul(level, correction);
    const bool capped = already_saturated || scaled.raw == Fp::max().raw;
    return capped && scaled.raw != Fp::max().raw ? Fp::max() : scaled;
}

inline std::size_t cluster_count_for(const std::vector<infer::InferenceObservation>& observations) {
    if (observations.empty()) return 0;
    std::size_t clusters = 1;
    for (std::size_t i = 1; i < observations.size(); ++i) {
        if (observations[i].at.seconds - observations[i - 1].at.seconds > 6 * 3600) {
            ++clusters;
        }
    }
    return clusters;
}

inline Result<CalibrationOutcome> run_inference(
    const Vault& vault,
    std::span<const DrugSpec* const> catalog,
    const CalibrationRequest& request,
    const CalibrationMethodInfo& info) {
    if (!is_modeled_analyte(request.analyte)) {
        return Result<CalibrationOutcome>::err(
            ErrorCode::unsupported,
            "analyte has no calibration model: " + std::string(to_string(request.analyte)));
    }

    const auto built_prior = build_forecast(
        vault.doses, catalog,
        ForecastRequest{request.from, request.to, request.step, request.max_rows});
    if (!built_prior.ok()) {
        return Result<CalibrationOutcome>::err(built_prior.error().code, built_prior.error().message);
    }
    const auto resolved = resolve_doses(vault.doses, catalog);
    if (!resolved.ok()) {
        return Result<CalibrationOutcome>::err(resolved.error().code, resolved.error().message);
    }

    std::vector<const LabResult*> candidates;
    std::size_t ignored_after_to = 0;
    for (const LabResult& lab : vault.labs) {
        if (lab.analyte != request.analyte) continue;
        if (lab.at.seconds > request.to.seconds) {
            ++ignored_after_to;
            continue;
        }
        const Status valid = validate_lab_result(lab);
        if (!valid.ok()) {
            return Result<CalibrationOutcome>::err(valid.error().code, valid.error().message);
        }
        candidates.push_back(&lab);
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const LabResult* a, const LabResult* b) {
                  if (a->at.seconds != b->at.seconds) return a->at.seconds < b->at.seconds;
                  return a->id < b->id;
              });

    std::int64_t anchor_seconds = request.from.seconds;
    for (const LabResult* lab : candidates) {
        if (lab->at.seconds < anchor_seconds) anchor_seconds = lab->at.seconds;
    }
    const Instant anchor{anchor_seconds};

    std::vector<Instant> forecast_times;
    for (const ForecastRow& row : built_prior.value()) forecast_times.push_back(row.at);

    const bool pd_testosterone = request.pd_model && request.analyte == Analyte::testosterone;
    std::vector<Instant> all_times;
    all_times.reserve(forecast_times.size() + candidates.size());
    for (Instant at : forecast_times) all_times.push_back(at);
    for (const LabResult* lab : candidates) all_times.push_back(lab->at);

    Result<std::vector<PdRow>> pd_prior_rows = Result<std::vector<PdRow>>::ok({});
    if (pd_testosterone) {
        pd_prior_rows = build_pd_rows_at_times(
            vault.profile, vault.doses, vault.labs, catalog, all_times, anchor, {});
        if (!pd_prior_rows.ok()) {
            return Result<CalibrationOutcome>::err(pd_prior_rows.error().code,
                                                   pd_prior_rows.error().message);
        }
    }

    std::vector<CalibrationForecastRow> forecast_rows;
    forecast_rows.reserve(forecast_times.size());
    for (std::size_t i = 0; i < forecast_times.size(); ++i) {
        PgMl prior_level;
        if (pd_testosterone) {
            prior_level = pgml_from_pd_level(pd_prior_rows.value()[i].t_total_pg_ml);
        } else {
            const ForecastRow& row = built_prior.value()[i];
            bool found = false;
            for (const AnalyteLevel& level : row.levels) {
                if (level.analyte == request.analyte) {
                    prior_level = level.value;
                    found = true;
                    break;
                }
            }
            if (!found) {
                return Result<CalibrationOutcome>::err(
                    ErrorCode::internal, "forecast row is missing requested analyte");
            }
        }
        forecast_rows.push_back(CalibrationForecastRow{forecast_times[i], prior_level, std::nullopt});
    }

    std::vector<CalibrationLabRow> lab_rows;
    lab_rows.reserve(candidates.size());
    std::size_t usable_count = 0;
    std::size_t excluded_count = 0;
    std::vector<infer::InferenceObservation> observations;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const LabResult& lab = *candidates[i];
        CalibrationLabRow row;
        row.lab = lab;
        row.measured = PgMl{lab.value_hundredths, false};
        if (pd_testosterone) {
            row.prior = pgml_from_pd_level(
                pd_prior_rows.value()[forecast_times.size() + i].t_total_pg_ml);
        } else {
            const auto predicted = predict_analyte_level(resolved.value(), request.analyte, lab.at);
            if (!predicted.ok()) {
                return Result<CalibrationOutcome>::err(predicted.error().code,
                                                       predicted.error().message);
            }
            row.prior = pgml_from_fp(predicted.value().level, predicted.value().saturated);
        }
        row.calibrated = std::nullopt;
        row.status = CalibrationLabStatus::excluded;
        if (row.measured.hundredths == 0) {
            row.reason = "measured value is zero";
        } else if (row.prior.capped) {
            row.reason = "model prediction saturates";
        } else if (row.prior.hundredths < 1) {
            row.reason = "no modeled concentration from recorded doses at collection time";
        } else {
            row.status = CalibrationLabStatus::used;
            ++usable_count;
            observations.push_back(infer::InferenceObservation{
                lab.id, lab.at, lab.value_hundredths});
        }
        if (row.status == CalibrationLabStatus::excluded) ++excluded_count;
        lab_rows.push_back(std::move(row));
    }

    bool fit_rho = false;
    bool fit_aa = false;
    bool has_aa = false;
    Instant aa_start{};
    std::string aa_note;
    if (info.method == CalibrationMethod::full_bayes && request.pd_model &&
        request.analyte == Analyte::testosterone) {
        fit_rho = true;
        std::optional<Instant> latest_usable;
        for (const infer::InferenceObservation& obs : observations) {
            if (!latest_usable.has_value() || obs.at.seconds > latest_usable->seconds) {
                latest_usable = obs.at;
            }
        }
        std::optional<Instant> earliest_antiandrogen;
        if (latest_usable.has_value()) {
            for (const auto& item : resolved.value()) {
                if (item.drug == nullptr || item.event == nullptr) continue;
                if (item.drug->class_name != "antiandrogen") continue;
                if (item.event->at.seconds > latest_usable->seconds) continue;
                if (!earliest_antiandrogen.has_value() ||
                    item.event->at.seconds < earliest_antiandrogen->seconds) {
                    earliest_antiandrogen = item.event->at;
                }
            }
        }
        if (!earliest_antiandrogen.has_value()) {
            aa_note = "no antiandrogen exposure before usable labs";
        } else {
            std::size_t usable_after = 0;
            for (const infer::InferenceObservation& obs : observations) {
                if (obs.at.seconds >= earliest_antiandrogen->seconds) ++usable_after;
            }
            if (usable_after < 2) {
                aa_note = "insufficient usable T labs after antiandrogen exposure to fit aa";
            } else {
                fit_aa = true;
                has_aa = true;
                aa_start = *earliest_antiandrogen;
            }
        }
    }

    const auto predictor_result = infer::Predictor::create(
        vault.profile, vault.doses, vault.labs, catalog,
        infer::instant_seconds_value(anchor));
    if (!predictor_result.ok()) {
        return Result<CalibrationOutcome>::err(predictor_result.error().code,
                                               predictor_result.error().message);
    }

    infer::InferenceRequest inference_request;
    inference_request.method_id = request.method_id;
    inference_request.analyte = request.analyte;
    inference_request.pd_model = request.pd_model;
    inference_request.fit_rho = fit_rho;
    inference_request.fit_aa = fit_aa;
    inference_request.has_aa = has_aa;
    inference_request.aa_start = aa_start;
    inference_request.min_labs = (info.method == CalibrationMethod::full_bayes &&
                                  pd_testosterone) ? 4 : 3;
    inference_request.min_clusters = 3;

    infer::MethodOutcome method_outcome;
    if (info.method == CalibrationMethod::full_bayes && pd_testosterone &&
        (usable_count < 4 || cluster_count_for(observations) < 3)) {
        method_outcome = infer::MethodOutcome::refuse(
            "full-bayes --pd testosterone requires at least 4 usable labs and 3 clusters; found " +
            std::to_string(usable_count) + " labs and " +
            std::to_string(cluster_count_for(observations)) + " clusters");
    } else {
        method_outcome = infer::run_inference_method(
            predictor_result.value(), inference_request, observations);
    }

    CalibrationOutcome outcome;
    outcome.analyte = request.analyte;
    outcome.method = info.method;
    outcome.method_id = std::string(info.id);
    outcome.method_name = std::string(info.name);
    outcome.method_description = std::string(info.description);
    outcome.usable_count = usable_count;
    outcome.excluded_count = excluded_count;
    outcome.ignored_after_to = ignored_after_to;
    outcome.inference_method = true;
    outcome.pd_model = request.pd_model;
    outcome.assumptions =
        infer::inference_assumptions(info.id, fit_rho, fit_aa);
    outcome.notes = method_outcome.notes;
    if (!aa_note.empty()) outcome.notes.push_back(aa_note);
    if (request.pd_model && info.id != "full-bayes") {
        outcome.notes.push_back(
            "PD latent factors are not fitted by this method; rho=1.0 and aa=1.0.");
    }
    {
        std::set<std::string> tracked;
        for (const ResolvedDose& item : resolved.value()) {
            if (item.event->at.seconds <= request.to.seconds &&
                !has_forecast(*item.drug)) {
                tracked.insert(std::string(item.drug->id));
            }
        }
        if (!tracked.empty()) {
            std::string line = "Tracked-only doses not modeled in this calibration: ";
            bool first = true;
            for (const std::string& id : tracked) {
                if (!first) line += ", ";
                line += id;
                first = false;
            }
            line += ".";
            outcome.notes.push_back(line);
        }
    }
    outcome.hypotheses = infer::format_inference_hypotheses(method_outcome);
    outcome.accepted = method_outcome.accepted;
    outcome.refusal_reason = method_outcome.refusal_reason;
    outcome.has_reference = method_outcome.has_reference;
    outcome.reference_summary = infer::format_inference_reference(method_outcome);
    outcome.uncertainty_note = infer::inference_uncertainty_note(info.id);

    if (method_outcome.accepted) {
        for (const infer::FactorInterval& factor : method_outcome.factors) {
            CalibrationFactorRow row;
            row.name = factor.name;
            row.estimate = infer::display_factor_from_log(factor.estimate_log);
            row.low = infer::display_factor_from_log(factor.low_log);
            row.high = infer::display_factor_from_log(factor.high_log);
            row.bound_contact = factor.bound_contact;
            if (row.bound_contact) outcome.bound_warning = true;
            outcome.factors.push_back(std::move(row));
        }

        const Fp s_factor = infer::factor_display_value(method_outcome, "s");
        const Fp k_factor = infer::factor_display_value(method_outcome, "k");

        if (pd_testosterone) {
            PdCalibrationOptions options;
            options.rho = fit_rho ? infer::factor_display_value(method_outcome, "rho") : Fp::one();
            options.aa = fit_aa ? infer::factor_display_value(method_outcome, "aa") : Fp::one();
            options.has_aa_start = fit_aa;
            options.aa_start = aa_start;
            options.ke_scale = Fp::one();
            options.t_scale = Fp::one();
            const auto calibrated_rows = build_pd_rows_at_times(
                vault.profile, vault.doses, vault.labs, catalog, all_times, anchor, options);
            if (!calibrated_rows.ok()) {
                return Result<CalibrationOutcome>::err(calibrated_rows.error().code,
                                                       calibrated_rows.error().message);
            }
            const auto log_k = infer::factor_log_value(method_outcome, "k");
            const auto& base = calibrated_rows.value();
            const auto calibrate_row = [&](std::size_t index, Instant at) {
                Fp value = sat_mul(base[index].t_total_pg_ml, s_factor);
                const Fp field = infer::pd_field_factor_at(predictor_result.value(), log_k, at);
                value = sat_mul(value, field);
                const Fp correction = infer::quantized_correction_at(method_outcome, at);
                value = sat_mul(value, correction);
                return pgml_from_fp(value, value.raw == Fp::max().raw);
            };
            for (std::size_t i = 0; i < forecast_times.size(); ++i) {
                forecast_rows[i].calibrated = calibrate_row(i, forecast_times[i]);
            }
            for (std::size_t i = 0; i < lab_rows.size(); ++i) {
                lab_rows[i].calibrated =
                    calibrate_row(forecast_times.size() + i, lab_rows[i].lab.at);
            }
        } else {
            for (CalibrationForecastRow& row : forecast_rows) {
                const auto level = predict_analyte_level(
                    resolved.value(), request.analyte, row.at, s_factor, k_factor);
                if (!level.ok()) {
                    return Result<CalibrationOutcome>::err(level.error().code,
                                                           level.error().message);
                }
                const Fp correction = infer::quantized_correction_at(method_outcome, row.at);
                const Fp scaled = corrected_level(level.value().level, correction,
                                                 level.value().saturated);
                row.calibrated = pgml_from_fp(scaled, scaled.raw == Fp::max().raw);
            }
            for (CalibrationLabRow& row : lab_rows) {
                const auto level = predict_analyte_level(
                    resolved.value(), request.analyte, row.lab.at, s_factor, k_factor);
                if (!level.ok()) continue;
                const Fp correction = infer::quantized_correction_at(method_outcome, row.lab.at);
                const Fp scaled = corrected_level(level.value().level, correction,
                                                 level.value().saturated);
                row.calibrated = pgml_from_fp(scaled, scaled.raw == Fp::max().raw);
            }
        }
    }

    outcome.forecast = std::move(forecast_rows);
    outcome.labs = std::move(lab_rows);
    return Result<CalibrationOutcome>::ok(std::move(outcome));
}

}  // namespace hrt::calibration_infer_detail
