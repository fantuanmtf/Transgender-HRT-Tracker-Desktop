#include "render/calibration_report.h"

#include <algorithm>
#include <ostream>
#include <string>
#include <vector>

#include "hrt/base/decimal_format.h"
#include "hrt/base/pgml.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/analyte.h"
#include "hrt/fit/grid.h"
#include "hrt/fit/registry.h"

namespace hrt::cli {
namespace {

void print_table(std::ostream& out, const std::vector<std::string>& headers,
                 const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::size_t> widths(headers.size(), 0);
    for (std::size_t column = 0; column < headers.size(); ++column) {
        widths[column] = headers[column].size();
    }
    for (const auto& row : rows) {
        for (std::size_t column = 0; column < row.size() && column < widths.size(); ++column) {
            widths[column] = std::max(widths[column], row[column].size());
        }
    }
    auto print_line = [&](const std::vector<std::string>& cells) {
        for (std::size_t column = 0; column < cells.size(); ++column) {
            if (column != 0) out << " | ";
            out << cells[column];
            if (cells[column].size() < widths[column]) {
                out << std::string(widths[column] - cells[column].size(), ' ');
            }
        }
        out << '\n';
    };
    print_line(headers);
    for (const auto& row : rows) print_line(row);
}

}  // namespace

void print_calibration_report(std::ostream& out, const CalibrationOutcome& outcome) {
    out << "Calibration: " << to_string(outcome.analyte) << " using " << outcome.method_id
        << '\n';
    out << outcome.method_name << ": " << outcome.method_description << '\n';
    if (outcome.inference_method) {
        out << "Model: " << (outcome.pd_model ? "pd" : "standard") << '\n';
    }

    if (outcome.inference_method) {
        out << "Assumptions: " << outcome.assumptions << '\n';
    } else {
        const CalibrationMethodSpec* spec = find_calibration_method(outcome.method_id);
        out << "Assumptions: ";
        if (spec != nullptr) {
            for (std::size_t i = 0; i < spec->factors.size(); ++i) {
                if (i != 0) out << "; ";
                const CalibrationFactorSpec& factor = spec->factors[i];
                out << factor.name << " = 2^t, bounded ["
                    << format_fp_decimal(factor_from_log2(factor.t_min), 3) << ", "
                    << format_fp_decimal(factor_from_log2(factor.t_max), 3) << "], log2("
                    << factor.name << ") ~ N(0, " << format_fp_decimal(factor.prior_sigma, 3)
                    << "^2)";
            }
            out << "; ";
        }
        out << "observation relative error 30%.\n";
    }

    if (outcome.accepted) {
        for (const CalibrationFactorRow& factor : outcome.factors) {
            out << "Fit accepted: " << factor.name << " = "
                << format_fp_decimal(factor.estimate, 3) << ", 90% interval ["
                << format_fp_decimal(factor.low, 3) << ", "
                << format_fp_decimal(factor.high, 3) << "]\n";
        }
        if (outcome.bound_warning) {
            if (outcome.inference_method) {
                out << "Bound warning: estimate or an interval endpoint is at or within 0.001 "
                       "log units of a prior bound; the fit is kept and the true factor may lie "
                       "outside the bounded range.\n";
            } else {
                out << "Bound warning: estimate is at or within one grid step of a prior bound; "
                       "the true factor may lie outside the bounded range.\n";
            }
        }
    } else {
        out << "Calibration refused: " << outcome.refusal_reason << '\n';
    }

    out << '\n';
    std::vector<std::string> forecast_headers{"TIME (UTC)", "PRIOR (pg/mL)"};
    if (outcome.accepted) forecast_headers.push_back("CALIBRATED (pg/mL)");
    std::vector<std::vector<std::string>> forecast_rows;
    forecast_rows.reserve(outcome.forecast.size());
    for (const CalibrationForecastRow& row : outcome.forecast) {
        std::vector<std::string> line{format_instant(row.at), format_pg_ml(row.prior)};
        if (outcome.accepted) {
            line.push_back(row.calibrated.has_value() ? format_pg_ml(*row.calibrated) : "");
        }
        forecast_rows.push_back(std::move(line));
    }
    print_table(out, forecast_headers, forecast_rows);

    out << '\n';
    std::vector<std::string> lab_headers{"TIME (UTC)", "MEASURED (pg/mL)", "PRIOR MODEL (pg/mL)"};
    if (outcome.accepted) lab_headers.push_back("CALIBRATED (pg/mL)");
    lab_headers.push_back("STATUS");
    std::vector<std::vector<std::string>> lab_rows;
    lab_rows.reserve(outcome.labs.size());
    for (const CalibrationLabRow& row : outcome.labs) {
        std::vector<std::string> line{format_instant(row.lab.at), format_pg_ml(row.measured),
                                      format_pg_ml(row.prior)};
        if (outcome.accepted) {
            line.push_back(row.calibrated.has_value() ? format_pg_ml(*row.calibrated) : "");
        }
        line.push_back(row.status == CalibrationLabStatus::used
                           ? "used"
                           : "excluded: " + row.reason);
        lab_rows.push_back(std::move(line));
    }
    print_table(out, lab_headers, lab_rows);

    out << "\nData quality: used " << outcome.usable_count << " lab(s), excluded "
        << outcome.excluded_count << " lab(s), ignored " << outcome.ignored_after_to
        << " lab(s) after --to.\n";
    if (outcome.inference_method) {
        if (!outcome.hypotheses.empty()) {
            out << "Hypothesis weights:\n";
            for (const std::string& line : outcome.hypotheses) out << "  " << line << '\n';
        }
        if (outcome.has_reference && !outcome.reference_summary.empty()) {
            out << outcome.reference_summary << '\n';
        }
        if (!outcome.notes.empty()) {
            out << "Notes:\n";
            for (const std::string& note : outcome.notes) out << "  " << note << '\n';
        }
        if (!outcome.uncertainty_note.empty()) {
            out << outcome.uncertainty_note << '\n';
        }
        if (outcome.accepted && outcome.factors.size() > 1) {
            out << "Factor intervals are marginal, not joint.\n";
        }
    } else {
        if (!outcome.notes.empty()) {
            out << "Notes:\n";
            for (const std::string& note : outcome.notes) out << "  " << note << '\n';
        }
        out << "Uncertainty: intervals are model-based 90% marginal credible intervals from the "
               "fixed log2 grid; they are not clinical confidence intervals.\n";
        if (outcome.accepted && outcome.factors.size() > 1) {
            out << "For exposure-ke, s and k intervals are marginal, not joint.\n";
        }
    }
    out << "Calibration only adjusts the model's displayed predicted levels; it does not change "
           "recorded doses or lab values.\n";
    out << "Model estimate only. Not medical advice. Do not change your prescribed dose based "
           "on this output.\n";
}

}  // namespace hrt::cli
