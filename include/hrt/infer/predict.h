#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "hrt/base/fp.h"
#include "hrt/base/result.h"
#include "hrt/base/time.h"
#include "hrt/drugs/common/drug_spec.h"
#include "hrt/model/dose_event.h"
#include "hrt/model/lab_result.h"
#include "hrt/model/profile.h"
#include "hrt/pd/age_baseline.h"
#include "hrt/pk/analyte_predictor.h"

namespace hrt::infer {

// Double-precision mirror of the canonical prediction equations. This header
// is part of the inference-only isolation boundary: doubles are allowed here
// to solve calibration equations, never to render model levels.
class Predictor {
public:
    static Result<Predictor> create(const Profile& profile,
                                    std::span<const DoseEvent> events,
                                    std::span<const LabResult> labs,
                                    std::span<const DrugSpec* const> catalog,
                                    double anchor_seconds) {
        Profile valid = profile;
        const Status profile_status = validate_profile(profile);
        if (!profile_status.ok()) {
            return Result<Predictor>::err(profile_status.error().code,
                                          profile_status.error().message);
        }
        const auto resolved = resolve_doses(events, catalog);
        if (!resolved.ok()) {
            return Result<Predictor>::err(resolved.error().code,
                                          resolved.error().message);
        }
        if (!std::isfinite(anchor_seconds)) {
            return Result<Predictor>::err(ErrorCode::invalid_argument,
                                          "prediction anchor must be finite");
        }
        Predictor out;
        out.profile_ = valid;
        out.resolved_ = resolved.value();
        out.anchor_seconds_ = anchor_seconds;
        for (const ResolvedDose& item : out.resolved_) {
            if (!item.drug->params.has_value() || !item.drug->analyte.has_value()) continue;
            if (*item.drug->analyte != Analyte::estradiol) continue;
            if (item.drug->route == Route::oral) {
                out.oral_estradiol_.push_back(item);
            } else {
                out.parenteral_estradiol_.push_back(item);
            }
            if (static_cast<double>(item.event->at.seconds) <= anchor_seconds) {
                if (!out.has_prior_e2_ ||
                    static_cast<double>(item.event->at.seconds) < out.earliest_prior_e2_) {
                    out.has_prior_e2_ = true;
                    out.earliest_prior_e2_ = static_cast<double>(item.event->at.seconds);
                }
            }
        }
        const AgeTestosteroneBaseline age_baseline =
            age_testosterone_baseline(profile.age_years);
        out.baseline_pg_ml_ = fp_to_double(age_baseline.testosterone_pg_ml);
        if (profile.baseline_testosterone_pg_ml != 0) {
            out.baseline_pg_ml_ =
                static_cast<double>(profile.baseline_testosterone_pg_ml) / 100.0;
        }
        out.gonadectomy_floor_ = profile.gonadectomy == Gonadectomy::gonadectomy;
        for (const LabResult& lab : labs) {
            const Status status = validate_lab_result(lab);
            if (!status.ok()) {
                return Result<Predictor>::err(status.error().code, status.error().message);
            }
            if (lab.analyte == Analyte::shbg) {
                out.shbg_labs_.emplace_back(static_cast<double>(lab.at.seconds),
                                            static_cast<double>(lab.value_hundredths) / 100.0);
            } else if (lab.analyte == Analyte::albumin) {
                out.albumin_labs_.emplace_back(static_cast<double>(lab.at.seconds),
                                               static_cast<double>(lab.value_hundredths) / 100.0);
            }
        }
        constexpr double kWarmupSeconds = 30.0 * 24.0 * 3600.0;
        out.t0_seconds_ = anchor_seconds;
        if (out.has_prior_e2_) {
            const double lower = std::max(0.0, anchor_seconds - kWarmupSeconds);
            out.t0_seconds_ = std::min(anchor_seconds,
                                       std::max(out.earliest_prior_e2_, lower));
        }
        return Result<Predictor>::ok(std::move(out));
    }

    bool log_standard(Analyte analyte, double log_s, double log_k,
                      const double* times, std::size_t count, double* out) const {
        return log_direct(analyte, log_s, log_k, times, count, out);
    }

    // PD E2 uses the exogenous E2 model; rho/aa do not change E2 output.
    bool log_pd_e2(double log_s, double log_k,
                   const double* times, std::size_t count, double* out) const {
        return log_direct(Analyte::estradiol, log_s, log_k, times, count, out);
    }

    // PD T prediction with optional latent aa step from aa_start_seconds.
    bool log_pd_t(double log_s, double log_k, double log_rho, double log_aa,
                  bool has_aa, double aa_start_seconds,
                  const double* times, std::size_t count, double* out) const {
        if (times == nullptr || out == nullptr) return false;
        if (!std::isfinite(log_s) || !std::isfinite(log_k) ||
            !std::isfinite(log_rho) || !std::isfinite(log_aa)) {
            return false;
        }
        const double s_scale = std::exp(log_s);
        const double k_scale = std::exp(log_k);
        const double rho = std::exp(log_rho);
        const double aa = std::exp(log_aa);
        if (!std::isfinite(s_scale) || !std::isfinite(k_scale) || !std::isfinite(rho) ||
            !std::isfinite(aa) || s_scale <= 0.0 || k_scale <= 0.0 || rho <= 0.0 ||
            aa <= 0.0) {
            return false;
        }

        std::vector<std::pair<double, std::size_t>> order;
        order.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            if (!std::isfinite(times[i])) return false;
            order.emplace_back(times[i], i);
        }
        std::stable_sort(order.begin(), order.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });

        double grid_cursor = t0_seconds_;
        double grid_hpg_r = 1.0;
        double grid_shbg = 40.0;
        const auto aa_factor = [&](double t) {
            return (has_aa && t >= aa_start_seconds) ? aa : 1.0;
        };
        const auto endogenous_t = [&](double t, double r) {
            const double base = gonadectomy_floor_ ? 200.0 : baseline_pg_ml_ * r;
            return base * aa_factor(t);
        };
        const auto step_state = [&](double& r, double& shbg, double start, double dt) {
            const double e2 = standard_level(Analyte::estradiol, start, 1.0);
            const double t_exo = standard_level(Analyte::testosterone, start, k_scale);
            const double oral = route_level(oral_estradiol_, start);
            const double parenteral = route_level(parenteral_estradiol_, start);
            const double effective_e2 = e2 * rho;
            const double t_total_start = t_exo + endogenous_t(start, r);
            const double hpg_target = 1.0 - 0.95 * effective_e2 / (50.0 + effective_e2);
            r = hpg_target + (r - hpg_target) * std::exp(-dt / 86400.0);
            const double u_o = oral * rho / 75.0;
            const double u_p = parenteral * rho / 500.0;
            const double rise = (3.0 * u_o + 2.0 * u_p) / (1.0 + u_o + u_p);
            const double t_ratio = t_total_start / 6000.0;
            const double t_factor = 1.0 - 0.4 * t_ratio / (1.0 + t_ratio);
            const double target = 40.0 * (1.0 + rise) * t_factor;
            shbg = target + (shbg - target) * std::exp(-std::log(2.0) * dt / 604800.0);
        };

        for (const auto& entry : order) {
            const double t = entry.first;
            while (grid_cursor + 3600.0 <= t) {
                step_state(grid_hpg_r, grid_shbg, grid_cursor, 3600.0);
                grid_cursor += 3600.0;
            }
            double hpg_r = grid_hpg_r;
            double shbg = grid_shbg;
            if (t > grid_cursor) step_state(hpg_r, shbg, grid_cursor, t - grid_cursor);
            const double t_exo = standard_level(Analyte::testosterone, t, k_scale);
            const double total = (t_exo + endogenous_t(t, hpg_r)) * s_scale;
            if (!std::isfinite(total) || total <= 0.0) return false;
            out[entry.second] = std::log(total);
        }
        return true;
    }

    const Profile& profile() const noexcept { return profile_; }

private:
    static double fp_to_double(Fp value) {
        return static_cast<double>(value.raw) / 4294967296.0;
    }

    bool log_direct(Analyte analyte, double log_s, double log_k,
                    const double* times, std::size_t count, double* out) const {
        if (times == nullptr || out == nullptr) return false;
        if (!std::isfinite(log_s) || !std::isfinite(log_k)) return false;
        const double s_scale = std::exp(log_s);
        const double k_scale = std::exp(log_k);
        if (!std::isfinite(s_scale) || !std::isfinite(k_scale) || s_scale <= 0.0 ||
            k_scale <= 0.0) {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (!std::isfinite(times[i])) return false;
            const double level = standard_level(analyte, times[i], k_scale) * s_scale;
            if (!std::isfinite(level) || level <= 0.0) return false;
            out[i] = std::log(level);
        }
        return true;
    }

    double standard_level(Analyte analyte, double time_seconds, double ke_scale) const {
        double total = 0.0;
        for (const ResolvedDose& item : resolved_) {
            if (!item.drug->params.has_value() || !item.drug->analyte.has_value()) continue;
            if (*item.drug->analyte != analyte) continue;
            total += bateman(item, time_seconds, ke_scale);
        }
        return total;
    }

    double route_level(const std::vector<ResolvedDose>& doses, double time_seconds) const {
        double total = 0.0;
        for (const ResolvedDose& item : doses) {
            total += bateman(item, time_seconds, 1.0);
        }
        return total;
    }

    static double bateman(const ResolvedDose& item, double time_seconds, double ke_scale) {
        if (item.event->dose_ug <= 0) return 0.0;
        const BatemanParams& params = *item.drug->params;
        const double elapsed = time_seconds - static_cast<double>(item.event->at.seconds);
        if (elapsed <= static_cast<double>(params.lag_seconds)) return 0.0;
        const double dt = elapsed - static_cast<double>(params.lag_seconds);
        const double ka = fp_to_double(params.ka_per_second);
        const double ke = fp_to_double(params.ke_per_second) * ke_scale;
        if (!(ka > 0.0) || !(ke > 0.0) || dt <= 0.0) return 0.0;
        const double a = std::exp(-ke * dt);
        double factor = 0.0;
        if (std::abs(ka - ke) < 1e-18) {
            factor = ka * dt * a;
        } else {
            const double b = std::exp(-ka * dt);
            factor = (ka / (ka - ke)) * (a - b);
        }
        const double base = fp_to_double(params.bioavailability) *
                            static_cast<double>(item.event->dose_ug) * 1000.0 /
                            fp_to_double(params.volume_l);
        return base * factor;
    }

    Profile profile_{};
    std::vector<ResolvedDose> resolved_;
    std::vector<ResolvedDose> oral_estradiol_;
    std::vector<ResolvedDose> parenteral_estradiol_;
    std::vector<std::pair<double, double>> shbg_labs_;
    std::vector<std::pair<double, double>> albumin_labs_;
    double anchor_seconds_{0.0};
    double t0_seconds_{0.0};
    double baseline_pg_ml_{0.0};
    bool gonadectomy_floor_{false};
    bool has_prior_e2_{false};
    double earliest_prior_e2_{0.0};
};

}  // namespace hrt::infer
