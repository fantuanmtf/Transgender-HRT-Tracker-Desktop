#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hrt/app/forecast.h"
#include "hrt/base/decimal_format.h"
#include "hrt/base/fp.h"
#include "hrt/base/pgml.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/fit/grid.h"
#include "hrt/fit/method.h"
#include "hrt/fit/registry.h"
#include "hrt/app/calibration_methods.h"
#include "hrt/infer/checks.h"
#include "hrt/infer/predict.h"
#include "hrt/infer/run.h"
#include "hrt/pd/pd_times.h"
#include "hrt/pk/analyte_predictor.h"
#include "hrt/model/lab_result.h"
#include "hrt/pk/analyte_predictor.h"
#include "hrt/store/vault.h"

namespace hrt {

struct CalibrationRequest {
    Analyte analyte{Analyte::estradiol};
    std::string method_id;
    Instant from{};
    Instant to{};
    Duration step{};
    std::size_t max_rows{10000};
    bool pd_model{false};
};

enum class CalibrationLabStatus { used, excluded };

struct CalibrationLabRow {
    LabResult lab;
    PgMl measured;
    PgMl prior;
    std::optional<PgMl> calibrated;
    CalibrationLabStatus status;
    std::string reason;
};

struct CalibrationFactorRow {
    std::string name;
    Fp estimate;
    Fp low;
    Fp high;
    bool bound_contact;
};

struct CalibrationForecastRow {
    Instant at;
    PgMl prior;
    std::optional<PgMl> calibrated;
};

struct CalibrationOutcome {
    Analyte analyte;
    CalibrationMethod method;
    std::string method_id;
    std::string method_name;
    std::string method_description;
    std::vector<CalibrationFactorRow> factors;
    std::vector<CalibrationForecastRow> forecast;
    std::vector<CalibrationLabRow> labs;
    std::size_t usable_count{0};
    std::size_t excluded_count{0};
    std::size_t ignored_after_to{0};
    bool accepted{false};
    std::string refusal_reason;
    bool bound_warning{false};
    bool inference_method{false};
    bool pd_model{false};
    std::string assumptions;
    std::vector<std::string> notes;
    std::vector<std::string> hypotheses;
    bool has_reference{false};
    std::string reference_summary;
    std::string uncertainty_note;
};

}  // namespace hrt

#include "hrt/app/calibration_infer_detail.h"

namespace hrt {

inline Result<CalibrationOutcome> run_calibration(
    const Vault& vault,
    std::span<const DrugSpec* const> catalog,
    const CalibrationRequest& request) {
    const CalibrationMethodInfo* info =
        find_calibration_method_info(request.method_id);
    if (info == nullptr) {
        return Result<CalibrationOutcome>::err(
            ErrorCode::invalid_argument,
            "unknown calibration method: " + request.method_id);
    }
    if (!is_modeled_analyte(request.analyte)) {
        return Result<CalibrationOutcome>::err(
            ErrorCode::unsupported,
            "analyte has no calibration model: " +
                std::string(to_string(request.analyte)));
    }
    if (info->inference) {
        return calibration_infer_detail::run_inference(vault, catalog, request,
                                                       *info);
    }
    if (request.pd_model) {
        return Result<CalibrationOutcome>::err(
            ErrorCode::invalid_argument,
            "--pd is not supported by method " + request.method_id);
    }
    const CalibrationMethodSpec* spec = find_calibration_method(request.method_id);
    if (spec == nullptr) {
        return Result<CalibrationOutcome>::err(
            ErrorCode::invalid_argument,
            "unknown calibration method: " + request.method_id);
    }

    const ForecastRequest forecast_request{request.from, request.to, request.step,
                                           request.max_rows};
    const auto prior_rows = build_forecast(vault.doses, catalog, forecast_request);
    if (!prior_rows.ok()) {
        return Result<CalibrationOutcome>::err(prior_rows.error().code,
                                               prior_rows.error().message);
    }
    const auto resolved = resolve_doses(vault.doses, catalog);
    if (!resolved.ok()) {
        return Result<CalibrationOutcome>::err(resolved.error().code,
                                               resolved.error().message);
    }

    std::set<std::string> tracked_only;
    for (const ResolvedDose& item : resolved.value()) {
        if (item.event->at.seconds <= request.to.seconds && !has_forecast(*item.drug)) {
            tracked_only.insert(std::string(item.drug->id));
        }
    }
    std::vector<std::string> calibration_notes;
    if (!tracked_only.empty()) {
        std::string line = "Tracked-only doses not modeled in this calibration: ";
        bool first = true;
        for (const std::string& id : tracked_only) {
            if (!first) line += ", ";
            line += id;
            first = false;
        }
        line += ".";
        calibration_notes.push_back(std::move(line));
    }

    std::vector<CalibrationForecastRow> forecast_rows;
    forecast_rows.reserve(prior_rows.value().size());
    for (const ForecastRow& row : prior_rows.value()) {
        PgMl prior{};
        bool found = false;
        for (const AnalyteLevel& level : row.levels) {
            if (level.analyte == request.analyte) {
                prior = level.value;
                found = true;
                break;
            }
        }
        if (!found) {
            return Result<CalibrationOutcome>::err(
                ErrorCode::internal, "forecast row is missing requested analyte");
        }
        forecast_rows.push_back(CalibrationForecastRow{row.at, prior, std::nullopt});
    }

    std::vector<const LabResult*> candidates;
    std::size_t ignored_after_to = 0;
    for (const LabResult& lab : vault.labs) {
        if (lab.analyte != request.analyte) continue;
        if (lab.at.seconds > request.to.seconds) {
            ++ignored_after_to;
            continue;
        }
        const auto valid = validate_lab_result(lab);
        if (!valid.ok()) {
            return Result<CalibrationOutcome>::err(valid.error().code,
                                                   valid.error().message);
        }
        candidates.push_back(&lab);
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const LabResult* a, const LabResult* b) {
                  if (a->at.seconds != b->at.seconds) {
                      return a->at.seconds < b->at.seconds;
                  }
                  return a->id < b->id;
              });

    std::vector<CalibrationLabRow> lab_rows;
    lab_rows.reserve(candidates.size());
    std::vector<CalibrationObservation> observations;
    std::set<std::int64_t> distinct_times;
    std::size_t usable_count = 0;
    std::size_t excluded_count = 0;
    for (const LabResult* lab : candidates) {
        const auto predicted =
            predict_analyte_level(resolved.value(), request.analyte, lab->at);
        if (!predicted.ok()) {
            return Result<CalibrationOutcome>::err(predicted.error().code,
                                                   predicted.error().message);
        }
        CalibrationLabRow row;
        row.lab = *lab;
        row.measured = PgMl{lab->value_hundredths, false};
        row.prior = pgml_from_fp(predicted.value().level, predicted.value().saturated);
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
            row.reason.clear();
            ++usable_count;
            distinct_times.insert(lab->at.seconds);
            observations.push_back(CalibrationObservation{
                lab->at, Fp::from_ratio(lab->value_hundredths, 100)});
        }
        if (row.status == CalibrationLabStatus::excluded) ++excluded_count;
        lab_rows.push_back(std::move(row));
    }

    std::vector<CalibrationFactorRow> factor_rows;
    bool accepted = false;
    bool bound_warning = false;
    std::string refusal_reason;
    if (usable_count < spec->min_usable_labs) {
        refusal_reason = "requires at least " + std::to_string(spec->min_usable_labs) +
                         " usable labs; found " + std::to_string(usable_count);
    } else if (distinct_times.size() < spec->min_distinct_times) {
        refusal_reason = "requires at least " + std::to_string(spec->min_distinct_times) +
                         " distinct collection times; found " +
                         std::to_string(distinct_times.size());
    } else {
        const CalibrationInput input{resolved.value(), request.analyte, observations};
        const auto evaluation = spec->evaluate(*spec, input);
        if (!evaluation.ok()) {
            return Result<CalibrationOutcome>::err(evaluation.error().code,
                                                   evaluation.error().message);
        }
        if (!evaluation.value().has_valid_grid) {
            refusal_reason = "no valid grid candidate (predictions zero or saturated)";
        } else {
            if (evaluation.value().factors.size() != spec->factors.size()) {
                return Result<CalibrationOutcome>::err(
                    ErrorCode::internal, "calibration method returned wrong factor count");
            }
            bool identifiable = true;
            for (std::size_t i = 0; i < spec->factors.size(); ++i) {
                const CalibrationFactorSpec& factor_spec = spec->factors[i];
                const CalibrationFactorEstimate& estimate = evaluation.value().factors[i];
                const Fp width = sat_sub(estimate.high_t, estimate.low_t);
                const Fp limit = sat_div(sat_sub(factor_spec.t_max, factor_spec.t_min),
                                         Fp::from_int(2));
                if (width > limit) {
                    refusal_reason =
                        "factor " + std::string(factor_spec.name) +
                        " is not identifiable: 90% interval width " +
                        format_fp_decimal(width, 3) + " log2 exceeds " +
                        format_fp_decimal(limit, 3) + " log2 limit";
                    identifiable = false;
                    break;
                }
            }
            if (identifiable) {
                accepted = true;
                for (std::size_t i = 0; i < spec->factors.size(); ++i) {
                    const CalibrationFactorEstimate& estimate = evaluation.value().factors[i];
                    factor_rows.push_back(CalibrationFactorRow{
                        std::string(spec->factors[i].name),
                        factor_from_log2(estimate.estimate_t),
                        factor_from_log2(estimate.low_t),
                        factor_from_log2(estimate.high_t),
                        estimate.bound_contact});
                    if (estimate.bound_contact) bound_warning = true;
                }
            }
        }
    }

    if (accepted) {
        const Fp s_scale = factor_rows[0].estimate;
        const Fp k_scale =
            factor_rows.size() > 1 ? factor_rows[1].estimate : Fp::one();
        for (CalibrationForecastRow& row : forecast_rows) {
            const auto predicted =
                predict_analyte_level(resolved.value(), request.analyte, row.at, s_scale,
                                      k_scale);
            if (!predicted.ok()) {
                return Result<CalibrationOutcome>::err(predicted.error().code,
                                                       predicted.error().message);
            }
            row.calibrated =
                pgml_from_fp(predicted.value().level, predicted.value().saturated);
        }
        for (CalibrationLabRow& row : lab_rows) {
            const auto predicted = predict_analyte_level(
                resolved.value(), request.analyte, row.lab.at, s_scale, k_scale);
            if (predicted.ok()) {
                row.calibrated =
                    pgml_from_fp(predicted.value().level, predicted.value().saturated);
            }
        }
    }

    CalibrationOutcome outcome;
    outcome.analyte = request.analyte;
    outcome.method = spec->method;
    outcome.method_id = std::string(spec->id);
    outcome.method_name = std::string(spec->display_name);
    outcome.method_description = std::string(spec->description);
    outcome.factors = std::move(factor_rows);
    outcome.forecast = std::move(forecast_rows);
    outcome.labs = std::move(lab_rows);
    outcome.usable_count = usable_count;
    outcome.excluded_count = excluded_count;
    outcome.ignored_after_to = ignored_after_to;
    outcome.accepted = accepted;
    outcome.refusal_reason = std::move(refusal_reason);
    outcome.bound_warning = bound_warning;
    outcome.notes = std::move(calibration_notes);
    return Result<CalibrationOutcome>::ok(std::move(outcome));
}

}  // namespace hrt
