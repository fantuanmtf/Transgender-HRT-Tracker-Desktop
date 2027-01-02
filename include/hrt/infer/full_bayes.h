#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "hrt/infer/checks.h"
#include "hrt/infer/constants.h"
#include "hrt/infer/matrix.h"
#include "hrt/infer/optimize.h"
#include "hrt/infer/stats.h"
#include "hrt/infer/types.h"

namespace hrt::infer {

struct FullBayesOptions {
    bool pd_model{false};
    bool fit_rho{false};
    bool fit_aa{false};
    std::size_t min_labs{3};
    std::size_t min_clusters{3};
};

namespace full_bayes_detail {

struct HypothesisSpec {
    std::string label;
    double tau_seconds;
    double share;
    double prior_weight;
};

inline std::string tau_label(double tau_seconds) {
    const double hours = tau_seconds / 3600.0;
    return std::to_string(static_cast<long long>(std::llround(hours)));
}

inline std::vector<HypothesisSpec> hypothesis_specs() {
    std::vector<HypothesisSpec> specs;
    specs.push_back({"no drift", 0.0, 0.0, 1.0 / 3.0});
    for (double tau : kDriftTauSeconds) {
        for (double share : kDriftShares) {
            std::string label = "drift " + tau_label(tau) + "h share " +
                                std::to_string(share);
            specs.push_back({label, tau, share, 1.0 / 9.0});
        }
    }
    return specs;
}

struct MixtureComponent {
    double mean;
    double sd;
};

inline double mixture_quantile_robust(const std::vector<double>& weights,
                                      const std::vector<MixtureComponent>& components,
                                      double probability) {
    std::vector<double> means;
    std::vector<double> sds;
    means.reserve(components.size());
    sds.reserve(components.size());
    for (const auto& component : components) {
        means.push_back(component.mean);
        sds.push_back(std::max(0.0, component.sd));
    }
    return mixture_quantile(weights, means, sds, probability);
}

}  // namespace full_bayes_detail

inline MethodOutcome evaluate_full_bayes(const InferenceProblem& problem,
                                         const FullBayesOptions& options) {
    const std::size_t n = problem.times.size();
    if (n < options.min_labs || problem.cluster_count < options.min_clusters) {
        return MethodOutcome::refuse(
            "full-bayes requires at least " + std::to_string(options.min_labs) +
            " usable labs and " + std::to_string(options.min_clusters) +
            " clusters; found " + std::to_string(n) + " labs and " +
            std::to_string(problem.cluster_count) + " clusters");
    }

    const std::size_t dim = 2 + (options.fit_rho ? 1 : 0) +
                            (options.fit_aa ? 1 : 0);
    const std::size_t rho_index = options.fit_rho ? 2 : 0;
    const std::size_t aa_index =
        options.fit_aa ? (2 + (options.fit_rho ? 1 : 0)) : 0;

    Vector lows(dim, 0.0);
    Vector highs(dim, 0.0);
    lows[0] = kLogSMin;
    highs[0] = kLogSMax;
    lows[1] = kLogKMin;
    highs[1] = kLogKMax;
    if (options.fit_rho) {
        lows[rho_index] = kLogRhoMin;
        highs[rho_index] = kLogRhoMax;
    }
    if (options.fit_aa) {
        lows[aa_index] = kLogAAMin;
        highs[aa_index] = kLogAAMax;
    }

    // Extended sample times for central-difference local slopes.
    std::vector<double> sample_times;
    sample_times.reserve(n * 3);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = problem.times[i];
        sample_times.push_back(std::max(0.0, t - kLocalSlopeStepSeconds));
        sample_times.push_back(t);
        sample_times.push_back(t + kLocalSlopeStepSeconds);
    }
    std::sort(sample_times.begin(), sample_times.end());
    sample_times.erase(std::unique(sample_times.begin(), sample_times.end()),
                       sample_times.end());
    const std::size_t sample_count = sample_times.size();

    auto index_of = [&sample_times](double t) -> std::size_t {
        const auto it = std::lower_bound(sample_times.begin(), sample_times.end(), t);
        if (it == sample_times.end() || *it != t) return sample_times.size();
        return static_cast<std::size_t>(it - sample_times.begin());
    };

    std::vector<std::size_t> lab_index(n, 0);
    std::vector<std::size_t> minus_index(n, 0);
    std::vector<std::size_t> plus_index(n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        lab_index[i] = index_of(problem.times[i]);
        minus_index[i] =
            index_of(std::max(0.0, problem.times[i] - kLocalSlopeStepSeconds));
        plus_index[i] = index_of(problem.times[i] + kLocalSlopeStepSeconds);
        if (lab_index[i] >= sample_count || minus_index[i] >= sample_count ||
            plus_index[i] >= sample_count) {
            return MethodOutcome::refuse("full-bayes could not build sample grid");
        }
    }

    // Field G(t;k) at baseline latent factors (rho=1, aa=1) and s=1.
    const std::size_t knot_count = kClearanceKnotCount;
    std::vector<Vector> knot_logs(
        knot_count, Vector(sample_count, -std::numeric_limits<double>::infinity()));

    auto parameter_with = [&](double log_s, double log_k, double log_rho,
                              double log_aa) {
        Vector theta(dim, 0.0);
        theta[0] = log_s;
        theta[1] = log_k;
        if (options.fit_rho) theta[rho_index] = log_rho;
        if (options.fit_aa) theta[aa_index] = log_aa;
        return theta;
    };

    for (std::size_t knot = 0; knot < knot_count; ++knot) {
        const double log_k = clearance_log_knot(knot);
        Vector theta = parameter_with(0.0, log_k, 0.0, 0.0);
        Vector out(sample_count, 0.0);
        if (!problem.log_predict(theta.data(), dim, sample_times.data(),
                                 sample_count, out.data())) {
            continue;
        }
        for (std::size_t s = 0; s < sample_count; ++s) {
            knot_logs[knot][s] = finite_value(out[s]) ? out[s] : -std::numeric_limits<double>::infinity();
        }
    }

    auto field_at = [&](double log_k, std::size_t sample) -> double {
        const double clamped =
            clamp_value(log_k, kLogKMin, kLogKMax);
        const double scaled =
            (clamped - kLogKMin) / (kLogKMax - kLogKMin) *
            static_cast<double>(knot_count - 1);
        const std::size_t low = static_cast<std::size_t>(
            std::min(static_cast<double>(knot_count - 1),
                     std::max(0.0, std::floor(scaled))));
        const std::size_t high = std::min(knot_count - 1, low + 1);
        const double fraction = scaled - static_cast<double>(low);
        const double a = knot_logs[low][sample];
        const double b = knot_logs[high][sample];
        if (!finite_value(a) || !finite_value(b)) return -std::numeric_limits<double>::infinity();
        return a + (b - a) * fraction;
    };

    Vector g0(sample_count, -std::numeric_limits<double>::infinity());
    for (std::size_t s = 0; s < sample_count; ++s) {
        g0[s] = field_at(0.0, s);
    }

    bool have_cached_p0 = false;
    double cached_rho = 0.0;
    double cached_aa = 0.0;
    Vector cached_p0;
    auto base_p0 = [&](const Vector& theta, Vector& p0) -> bool {
        if (!options.fit_rho && !options.fit_aa) {
            p0 = g0;
            return true;
        }
        const double rho = options.fit_rho ? theta[rho_index] : 0.0;
        const double aa = options.fit_aa ? theta[aa_index] : 0.0;
        if (have_cached_p0 && rho == cached_rho && aa == cached_aa) {
            p0 = cached_p0;
            return true;
        }
        Vector theta0 = parameter_with(0.0, 0.0, rho, aa);
        p0.assign(sample_count, -std::numeric_limits<double>::infinity());
        if (!problem.log_predict(theta0.data(), dim, sample_times.data(),
                                 sample_count, p0.data())) {
            return false;
        }
        for (std::size_t s = 0; s < sample_count; ++s) {
            if (!finite_value(p0[s])) return false;
        }
        cached_rho = rho;
        cached_aa = aa;
        cached_p0 = p0;
        have_cached_p0 = true;
        return true;
    };

    auto log_prior = [&](const Vector& theta) -> double {
        for (std::size_t i = 0; i < dim; ++i) {
            if (theta[i] < lows[i] - 1e-12 || theta[i] > highs[i] + 1e-12) {
                return -std::numeric_limits<double>::infinity();
            }
        }
        double value =
            log_prior_student_t(theta[0], kStudentNu, kFullBayesStudentScaleS) +
            log_prior_normal(theta[1], 0.0, kDefaultPriorSdK);
        if (options.fit_rho) {
            value += log_prior_normal(theta[rho_index], 0.0,
                                      kDefaultPriorSdRho);
        }
        if (options.fit_aa) {
            value += log_prior_normal(theta[aa_index], 0.0,
                                      kDefaultPriorSdAA);
        }
        return finite_value(value) ? value : -std::numeric_limits<double>::infinity();
    };

    struct ObjectiveData {
        double tau_seconds{0.0};
        double share{0.0};
    };

    auto build_covariance = [&](const ObjectiveData& data,
                                const Vector& log_sd,
                                Matrix& covariance,
                                double& logdet) -> bool {
        covariance.assign(n, Vector(n, 0.0));
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = 0; j < n; ++j) {
                double value = 0.0;
                if (data.tau_seconds > 0.0 && data.share > 0.0) {
                    value = data.share * kOuStationaryVar *
                            std::exp(-std::abs(problem.times[i] -
                                               problem.times[j]) /
                                     data.tau_seconds);
                }
                if (i == j) value += log_sd[i] * log_sd[i];
                covariance[i][j] = value;
            }
        }
        logdet = logdet_matrix(covariance);
        return finite_value(logdet);
    };

    auto evaluate_objective_data =
        [&](const ObjectiveData& data, const Vector& theta, Vector& y_out,
            Vector& sigma_out, Matrix& inv_cov_out, bool need_inv) -> double {
        Vector p0;
        if (!base_p0(theta, p0)) return std::numeric_limits<double>::infinity();
        const double log_s = theta[0];
        const double log_k = theta[1];

        Vector y(n, 0.0);
        Vector sigma(n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            const double base_l =
                p0[lab_index[i]] + log_s +
                field_at(log_k, lab_index[i]) - g0[lab_index[i]];
            if (!finite_value(base_l)) return std::numeric_limits<double>::infinity();
            y[i] = problem.log_obs[i] - base_l;
            const double minus_l =
                p0[minus_index[i]] + log_s +
                field_at(log_k, minus_index[i]) - g0[minus_index[i]];
            const double plus_l =
                p0[plus_index[i]] + log_s +
                field_at(log_k, plus_index[i]) - g0[plus_index[i]];
            const double dt =
                sample_times[plus_index[i]] - sample_times[minus_index[i]];
            const double slope =
                (dt > 0.0 && finite_value(minus_l) && finite_value(plus_l))
                    ? (plus_l - minus_l) / dt
                    : 0.0;
            const double obs = problem.obs_values[i];
            const double sigma_sq =
                kMeasSigma * kMeasSigma +
                (obs > 0.0 ? (kAssayFloorPgMl / obs) * (kAssayFloorPgMl / obs)
                           : kMaxLabSd * kMaxLabSd) +
                (kDrawTimeSdSeconds * slope) *
                    (kDrawTimeSdSeconds * slope);
            sigma[i] = std::min(kMaxLabSd, std::sqrt(std::max(0.0, sigma_sq)));
            if (!finite_value(sigma[i]) || !finite_value(y[i])) return std::numeric_limits<double>::infinity();
        }

        Matrix covariance;
        double logdet = 0.0;
        if (!build_covariance(data, sigma, covariance, logdet)) {
            return std::numeric_limits<double>::infinity();
        }
        Vector z(n, 0.0);
        if (!solve_linear(covariance, y, z)) return std::numeric_limits<double>::infinity();
        const double quad = dot(y, z);
        if (!finite_value(quad)) return std::numeric_limits<double>::infinity();
        const double log_likelihood =
            -0.5 * (quad + logdet + static_cast<double>(n) * std::log(2.0 * kPi));
        if (!finite_value(log_likelihood)) return std::numeric_limits<double>::infinity();
        const double prior = log_prior(theta);
        if (!finite_value(prior)) return std::numeric_limits<double>::infinity();
        const double j = -prior - log_likelihood;
        if (!finite_value(j)) return std::numeric_limits<double>::infinity();

        y_out = std::move(y);
        sigma_out = std::move(sigma);
        if (need_inv && !invert_matrix(covariance, inv_cov_out)) {
            return std::numeric_limits<double>::infinity();
        }
        return j;
    };

    struct FittedHypothesis {
        full_bayes_detail::HypothesisSpec spec;
        bool valid{false};
        Vector theta;
        Matrix covariance;
        Matrix inv_cov;
        Vector y;
        double log_z{-std::numeric_limits<double>::infinity()};
        double weight{0.0};
        double j{-std::numeric_limits<double>::infinity()};
    };

    const auto specs = full_bayes_detail::hypothesis_specs();
    std::vector<FittedHypothesis> fitted;
    fitted.reserve(specs.size());

    const std::size_t start_knots[5] = {0, 5, 10, 15, 20};
    for (const auto& spec : specs) {
        FittedHypothesis hypothesis;
        hypothesis.spec = spec;
        const ObjectiveData data{spec.tau_seconds, spec.share};
        auto objective = [&](const Vector& theta) -> double {
            Vector y;
            Vector sigma;
            Matrix inv_cov;
            return evaluate_objective_data(data, theta, y, sigma, inv_cov, false);
        };
        OptimizationResult best;
        for (std::size_t knot : start_knots) {
            Vector x0(dim, 0.0);
            x0[1] = clearance_log_knot(knot);
            const OptimizationResult candidate =
                minimize_bfgs(objective, x0, lows, highs,
                              static_cast<int>(kMaxIterations), 1e-7);
            if (!candidate.ok || !finite_value(candidate.value)) continue;
            if (!best.ok || candidate.value < best.value) best = candidate;
        }
        if (!best.ok || !finite_value(best.value)) {
            fitted.push_back(std::move(hypothesis));
            continue;
        }
        const double j_map = best.value;
        const Matrix hessian =
            numeric_hessian(objective, best.x, lows, highs, 1e-4);
        const double logdet_h = logdet_matrix(hessian);
        Matrix covariance;
        if (!finite_value(logdet_h) || !invert_matrix(hessian, covariance)) {
            fitted.push_back(std::move(hypothesis));
            continue;
        }
        bool covariance_ok = true;
        for (std::size_t i = 0; i < dim; ++i) {
            if (!finite_value(covariance[i][i]) || covariance[i][i] <= 0.0) {
                covariance_ok = false;
            }
        }
        if (!covariance_ok) {
            fitted.push_back(std::move(hypothesis));
            continue;
        }
        Vector y;
        Vector sigma;
        Matrix inv_cov;
        const double check =
            evaluate_objective_data(data, best.x, y, sigma, inv_cov, true);
        if (!finite_value(check)) {
            fitted.push_back(std::move(hypothesis));
            continue;
        }
        hypothesis.valid = true;
        hypothesis.theta = best.x;
        hypothesis.covariance = std::move(covariance);
        hypothesis.inv_cov = std::move(inv_cov);
        hypothesis.y = std::move(y);
        hypothesis.j = j_map;
        hypothesis.log_z =
            -j_map +
            static_cast<double>(dim) * 0.5 * std::log(2.0 * kPi) -
            0.5 * logdet_h;
        fitted.push_back(std::move(hypothesis));
    }

    double max_log_weighted = -std::numeric_limits<double>::infinity();
    for (const auto& hypothesis : fitted) {
        if (!hypothesis.valid || !finite_value(hypothesis.log_z)) continue;
        const double value = std::log(hypothesis.spec.prior_weight) +
                             hypothesis.log_z;
        if (value > max_log_weighted) max_log_weighted = value;
    }
    if (!finite_value(max_log_weighted)) {
        return MethodOutcome::refuse(
            "full-bayes found no valid Laplace approximation");
    }
    double weight_sum = 0.0;
    for (auto& hypothesis : fitted) {
        if (!hypothesis.valid || !finite_value(hypothesis.log_z)) continue;
        const double value = std::log(hypothesis.spec.prior_weight) +
                             hypothesis.log_z - max_log_weighted;
        hypothesis.weight = std::exp(value);
        weight_sum += hypothesis.weight;
    }
    if (!finite_value(weight_sum) || weight_sum <= 0.0) {
        return MethodOutcome::refuse(
            "full-bayes posterior weights are not finite");
    }
    for (auto& hypothesis : fitted) {
        hypothesis.weight /= weight_sum;
    }

    MethodOutcome outcome;
    outcome.accepted = true;
    outcome.time_varying = true;

    for (const auto& hypothesis : fitted) {
        const double weight =
            hypothesis.valid ? hypothesis.weight : 0.0;
        outcome.hypothesis_weights.emplace_back(hypothesis.spec.label, weight);
    }

    struct ValidView {
        const FittedHypothesis* hypothesis;
    };
    std::vector<const FittedHypothesis*> valid;
    for (const auto& hypothesis : fitted) {
        if (hypothesis.valid && hypothesis.weight > 0.0) {
            valid.push_back(&hypothesis);
        }
    }
    std::vector<double> valid_weights;
    valid_weights.reserve(valid.size());
    for (const auto* hypothesis : valid) {
        valid_weights.push_back(hypothesis->weight);
    }

    struct FactorMeta {
        std::string name;
        std::size_t index;
        double low_bound;
        double high_bound;
        double prior_sigma;
        std::string prior_label;
    };
    std::vector<FactorMeta> factor_meta;
    factor_meta.push_back({"s", 0, kLogSMin, kLogSMax, kDefaultPriorSdS,
                           "ln s ~ Student-t(nu=4, scale=0.5)"});
    factor_meta.push_back({"k", 1, kLogKMin, kLogKMax, kDefaultPriorSdK,
                           "ln k ~ N(0, 0.35^2)"});
    if (options.fit_rho) {
        factor_meta.push_back({"rho", rho_index, kLogRhoMin, kLogRhoMax,
                               kDefaultPriorSdRho, "ln rho ~ N(0, 0.5^2)"});
    }
    if (options.fit_aa) {
        factor_meta.push_back({"aa", aa_index, kLogAAMin, kLogAAMax,
                               kDefaultPriorSdAA, "ln aa ~ N(0, 1.0^2)"});
    }

    for (const auto& meta : factor_meta) {
        double estimate = 0.0;
        std::vector<full_bayes_detail::MixtureComponent> components;
        for (const auto* hypothesis : valid) {
            estimate += hypothesis->weight * hypothesis->theta[meta.index];
            components.push_back(
                {hypothesis->theta[meta.index],
                 std::sqrt(std::max(0.0, hypothesis->covariance[meta.index][meta.index]))});
        }
        const double low = full_bayes_detail::mixture_quantile_robust(
            valid_weights, components, 0.05);
        const double high = full_bayes_detail::mixture_quantile_robust(
            valid_weights, components, 0.95);
        outcome.factors.push_back(make_factor_interval(
            meta.name, estimate, low, high, meta.low_bound, meta.high_bound,
            meta.prior_sigma, meta.prior_label));
    }

    const std::string refusal = width_refusal(outcome.factors);
    if (!refusal.empty()) {
        MethodOutcome refused = MethodOutcome::refuse(refusal);
        refused.notes.push_back("Laplace approximation, model-based uncertainty.");
        refused.notes.push_back("Drift interval excludes parameter uncertainty.");
        if (options.pd_model && !options.fit_rho) {
            refused.notes.push_back(
                "PD latent factors do not affect estradiol and are not applicable.");
        }
        if (options.fit_rho) {
            refused.notes.push_back(
                "Latent rho is a model sensitivity factor, not a diagnosis or receptor test.");
        }
        if (options.fit_aa) {
            refused.notes.push_back(
                "Latent aa is a residual non-causal individual factor, not drug concentration or proof of drug effect.");
        }
        return refused;
    }

    // Build drift correction mixture and reference interval.
    struct DriftCapture {
        double weight;
        double tau_seconds;
        double share;
        Vector alpha;
    };
    std::vector<DriftCapture> drift_capture;
    std::vector<double> drift_times = problem.times;
    for (const auto* hypothesis : valid) {
        DriftCapture capture;
        capture.weight = hypothesis->weight;
        capture.tau_seconds = hypothesis->spec.tau_seconds;
        capture.share = hypothesis->spec.share;
        if (capture.tau_seconds > 0.0 && capture.share > 0.0) {
            capture.alpha =
                mat_vec(hypothesis->inv_cov, hypothesis->y);
        } else {
            capture.alpha.assign(n, 0.0);
        }
        drift_capture.push_back(std::move(capture));
    }
    outcome.log_correction = [drift_capture, drift_times](double t) -> double {
        double mu_mix = 0.0;
        for (const auto& capture : drift_capture) {
            if (capture.tau_seconds <= 0.0 || capture.share <= 0.0) continue;
            double mu = 0.0;
            for (std::size_t i = 0; i < drift_times.size(); ++i) {
                const double c =
                    capture.share * kOuStationaryVar *
                    std::exp(-std::abs(t - drift_times[i]) /
                             capture.tau_seconds);
                mu += c * capture.alpha[i];
            }
            mu_mix += capture.weight * mu;
        }
        return mu_mix;
    };

    if (!problem.times.empty()) {
        const double t_ref = problem.times.back();
        outcome.has_reference = true;
        outcome.reference_time_seconds = t_ref;
        double mu_mix = 0.0;
        std::vector<full_bayes_detail::MixtureComponent> components;
        for (const auto* hypothesis : valid) {
            double mu = 0.0;
            double variance = 0.0;
            if (hypothesis->spec.tau_seconds > 0.0 &&
                hypothesis->spec.share > 0.0) {
                const std::size_t m = problem.times.size();
                Vector c(m, 0.0);
                for (std::size_t i = 0; i < m; ++i) {
                    c[i] = hypothesis->spec.share * kOuStationaryVar *
                           std::exp(-std::abs(t_ref - problem.times[i]) /
                                    hypothesis->spec.tau_seconds);
                }
                const Vector invc = mat_vec(hypothesis->inv_cov, c);
                mu = dot(c, mat_vec(hypothesis->inv_cov, hypothesis->y));
                variance = hypothesis->spec.share * kOuStationaryVar -
                           dot(c, invc);
                if (variance < 0.0) variance = 0.0;
            }
            mu_mix += hypothesis->weight * mu;
            components.push_back({mu, std::sqrt(variance)});
        }
        outcome.reference_log_factor = mu_mix;
        outcome.reference_low_log =
            full_bayes_detail::mixture_quantile_robust(valid_weights,
                                                       components, 0.05);
        outcome.reference_high_log =
            full_bayes_detail::mixture_quantile_robust(valid_weights,
                                                       components, 0.95);
    }

    outcome.notes.push_back("Laplace approximation, model-based uncertainty.");
    outcome.notes.push_back("Drift interval excludes parameter uncertainty.");
    if (options.pd_model && !options.fit_rho) {
        outcome.notes.push_back(
            "PD latent factors do not affect estradiol and are not applicable.");
    }
    if (options.fit_rho) {
        outcome.notes.push_back(
            "Latent rho is a model sensitivity factor, not a diagnosis or receptor test.");
    }
    if (options.fit_aa) {
        outcome.notes.push_back(
            "Latent aa is a residual non-causal individual factor, not drug concentration or proof of drug effect.");
    }
    return outcome;
}

}  // namespace hrt::infer
