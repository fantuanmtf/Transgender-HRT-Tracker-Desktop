#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

#include "hrt/app/calibration.h"
#include "hrt/base/fp_exp.h"
#include "hrt/base/pgml.h"
#include "hrt/drugs/catalog.h"
#include "hrt/fit/grid.h"
#include "hrt/model/lab_result.h"
#include "hrt/pk/analyte_predictor.h"
#include "support/test.h"

namespace {

constexpr std::int64_t kT0 = 1767225600;
constexpr std::int64_t kDay = 86400;
constexpr std::int64_t kHour = 3600;

hrt::LabResult synthetic_lab(std::uint64_t id, hrt::Analyte analyte, std::int64_t at,
                             const std::vector<hrt::ResolvedDose>& resolved,
                             hrt::Fp s_scale, hrt::Fp ke_scale = hrt::Fp::one()) {
    const auto level = hrt::predict_analyte_level(resolved, analyte, hrt::Instant{at},
                                                  s_scale, ke_scale).value();
    const auto pgml = hrt::pgml_from_fp(level.level, level.saturated);
    return hrt::LabResult{id, analyte, pgml.hundredths,
                          std::string(hrt::canonical_lab_unit(analyte)), hrt::Instant{at}};
}

hrt::CalibrationRequest make_request(hrt::Analyte analyte, std::string method,
                                     std::int64_t from, std::int64_t to,
                                     std::int64_t step) {
    return hrt::CalibrationRequest{analyte, std::move(method), hrt::Instant{from},
                                   hrt::Instant{to}, hrt::Duration{step}, 10000};
}

}  // namespace

TEST(calibration_refuses_sparse_and_missing_dose_context) {
    const auto catalog = hrt::all_drugs();
    hrt::Vault vault{};
    vault.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto request = make_request(hrt::Analyte::testosterone, "exposure", kT0,
                                      kT0 + 5 * kDay, kDay);
    const auto no_labs = hrt::run_calibration(vault, catalog, request);
    ASSERT_TRUE(no_labs.ok());
    EXPECT_FALSE(no_labs.value().accepted);
    EXPECT_EQ(no_labs.value().refusal_reason,
              "requires at least 2 usable labs; found 0");

    const auto resolved = hrt::resolve_doses(vault.doses, catalog).value();
    const auto lab = synthetic_lab(1, hrt::Analyte::testosterone, kT0 + 2 * kDay,
                                   resolved, hrt::Fp::one());
    vault.labs.push_back(lab);
    const auto one_lab = hrt::run_calibration(vault, catalog, request);
    ASSERT_TRUE(one_lab.ok());
    EXPECT_FALSE(one_lab.value().accepted);
    EXPECT_EQ(one_lab.value().refusal_reason,
              "requires at least 2 usable labs; found 1");

    hrt::Vault before_dose = vault;
    before_dose.labs.clear();
    before_dose.labs.push_back(hrt::LabResult{1, hrt::Analyte::testosterone, 10000, "pg/mL",
                                               hrt::Instant{kT0 - kDay}});
    const auto missing_context = hrt::run_calibration(before_dose, catalog, request);
    ASSERT_TRUE(missing_context.ok());
    EXPECT_FALSE(missing_context.value().accepted);
    ASSERT_EQ(missing_context.value().labs.size(), 1U);
    EXPECT_EQ(missing_context.value().labs[0].status,
              hrt::CalibrationLabStatus::excluded);
    EXPECT_EQ(missing_context.value().labs[0].reason,
              "no modeled concentration from recorded doses at collection time");
}

TEST(calibration_exposure_recovers_synthetic_scale_and_is_read_only) {
    const auto catalog = hrt::all_drugs();
    hrt::Vault vault{};
    for (int i = 0; i <= 5; ++i) {
        vault.doses.push_back({static_cast<std::uint64_t>(i + 1), "estradiol_oral", 2000,
                               hrt::Instant{kT0 + i * kDay}});
    }
    const auto resolved = hrt::resolve_doses(vault.doses, catalog).value();
    const hrt::Fp s_true = hrt::factor_from_log2(hrt::Fp::from_ratio(-1, 2));
    std::uint64_t lab_id = 1;
    for (int hour = 48; hour <= 96; hour += 4) {
        vault.labs.push_back(synthetic_lab(lab_id++, hrt::Analyte::estradiol,
                                           kT0 + hour * kHour, resolved, s_true));
    }
    const hrt::Vault copy = vault;
    const auto request = make_request(hrt::Analyte::estradiol, "exposure", kT0,
                                      kT0 + 5 * kDay, 12 * kHour);
    const auto result = hrt::run_calibration(vault, catalog, request);
    ASSERT_TRUE(result.ok());
    const auto& out = result.value();
    EXPECT_TRUE(out.accepted);
    EXPECT_EQ(out.method, hrt::CalibrationMethod::exposure);
    ASSERT_EQ(out.factors.size(), 1U);
    EXPECT_EQ(out.factors[0].name, "s");
    const hrt::Fp tolerance = hrt::Fp::from_ratio(1, 100);
    EXPECT_TRUE(out.factors[0].estimate >=
                hrt::sat_sub(hrt::sat_mul(s_true, hrt::Fp::from_ratio(989, 1000)),
                             tolerance));
    EXPECT_TRUE(out.factors[0].estimate <=
                hrt::sat_add(hrt::sat_mul(s_true, hrt::Fp::from_ratio(1011, 1000)),
                             tolerance));
    EXPECT_TRUE(out.factors[0].low <= hrt::sat_add(s_true, tolerance));
    EXPECT_TRUE(hrt::sat_add(out.factors[0].high, tolerance) >= s_true);
    EXPECT_TRUE(vault == copy);
    ASSERT_EQ(out.forecast.size(),
              static_cast<std::size_t>((request.to.seconds - request.from.seconds) /
                                       request.step.seconds) + 1U);
    for (const auto& row : out.forecast) {
        EXPECT_TRUE(row.calibrated.has_value());
    }
    ASSERT_EQ(out.labs.size(), 13U);
    EXPECT_EQ(out.usable_count, 13U);
    EXPECT_EQ(out.excluded_count, 0U);
    for (const auto& row : out.labs) {
        EXPECT_EQ(row.status, hrt::CalibrationLabStatus::used);
        EXPECT_TRUE(row.calibrated.has_value());
    }

    const auto again = hrt::run_calibration(vault, catalog, request).value();
    EXPECT_EQ(again.accepted, out.accepted);
    EXPECT_EQ(again.factors.size(), out.factors.size());
    EXPECT_EQ(again.factors[0].estimate.raw, out.factors[0].estimate.raw);
    EXPECT_EQ(again.factors[0].low.raw, out.factors[0].low.raw);
    EXPECT_EQ(again.factors[0].high.raw, out.factors[0].high.raw);
    EXPECT_EQ(again.forecast.size(), out.forecast.size());
    EXPECT_EQ(again.forecast.back().calibrated->hundredths,
              out.forecast.back().calibrated->hundredths);
}

TEST(calibration_exposure_ke_recovers_synthetic_pair) {
    const auto catalog = hrt::all_drugs();
    hrt::Vault vault{};
    vault.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto resolved = hrt::resolve_doses(vault.doses, catalog).value();
    const hrt::Fp s_true = hrt::factor_from_log2(hrt::Fp::from_ratio(1, 4));
    const hrt::Fp k_true = hrt::factor_from_log2(hrt::Fp::from_ratio(-1, 4));
    const int days[] = {2, 5, 9, 14};
    std::uint64_t id = 1;
    for (const int day : days) {
        vault.labs.push_back(synthetic_lab(id++, hrt::Analyte::testosterone,
                                           kT0 + day * kDay, resolved, s_true, k_true));
    }
    const auto request = make_request(hrt::Analyte::testosterone, "exposure-ke", kT0,
                                      kT0 + 14 * kDay, kDay);
    const auto result = hrt::run_calibration(vault, catalog, request);
    ASSERT_TRUE(result.ok());
    const auto& out = result.value();
    EXPECT_TRUE(out.accepted);
    EXPECT_EQ(out.method, hrt::CalibrationMethod::exposure_ke);
    ASSERT_EQ(out.factors.size(), 2U);
    EXPECT_EQ(out.factors[0].name, "s");
    EXPECT_EQ(out.factors[1].name, "k");
    const hrt::Fp tol_s = hrt::Fp::from_ratio(1, 100);
    const hrt::Fp tol_k = hrt::Fp::from_ratio(1, 50);
    EXPECT_TRUE(out.factors[0].estimate >=
                hrt::sat_sub(hrt::sat_mul(s_true, hrt::Fp::from_ratio(98, 100)),
                             tol_s));
    EXPECT_TRUE(out.factors[0].estimate <=
                hrt::sat_add(hrt::sat_mul(s_true, hrt::Fp::from_ratio(102, 100)),
                             tol_s));
    EXPECT_TRUE(out.factors[1].estimate >=
                hrt::sat_sub(hrt::sat_mul(k_true, hrt::Fp::from_ratio(97, 100)),
                             tol_k));
    EXPECT_TRUE(out.factors[1].estimate <=
                hrt::sat_add(hrt::sat_mul(k_true, hrt::Fp::from_ratio(103, 100)),
                             tol_k));
    EXPECT_TRUE(out.factors[0].low <= hrt::sat_add(s_true, tol_s));
    EXPECT_TRUE(hrt::sat_add(out.factors[0].high, tol_s) >= s_true);
    EXPECT_TRUE(out.factors[1].low <= hrt::sat_add(k_true, tol_k));
    EXPECT_TRUE(hrt::sat_add(out.factors[1].high, tol_k) >= k_true);
    EXPECT_TRUE(!out.forecast.empty());
    for (const auto& row : out.forecast) {
        EXPECT_TRUE(row.calibrated.has_value());
    }
}

TEST(calibration_exposure_ke_refuses_uninformative_shape) {
    const auto catalog = hrt::all_drugs();
    hrt::Vault vault{};
    vault.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto resolved = hrt::resolve_doses(vault.doses, catalog).value();
    const auto first = synthetic_lab(1, hrt::Analyte::testosterone, kT0 + 2 * kHour,
                                     resolved, hrt::Fp::one());
    const auto second = synthetic_lab(3, hrt::Analyte::testosterone, kT0 + 3 * kHour,
                                      resolved, hrt::Fp::one());
    vault.labs = {first,
                  hrt::LabResult{2, hrt::Analyte::testosterone, first.value_hundredths,
                                 "pg/mL", hrt::Instant{kT0 + 2 * kHour}},
                  second,
                  hrt::LabResult{4, hrt::Analyte::testosterone, second.value_hundredths,
                                 "pg/mL", hrt::Instant{kT0 + 3 * kHour}}};
    const auto request = make_request(hrt::Analyte::testosterone, "exposure-ke", kT0,
                                      kT0 + kDay, 6 * kHour);
    const auto result = hrt::run_calibration(vault, catalog, request);
    ASSERT_TRUE(result.ok());
    const auto& out = result.value();
    EXPECT_FALSE(out.accepted);
    EXPECT_TRUE(out.refusal_reason.find("factor k is not identifiable") != std::string::npos);
    EXPECT_TRUE(out.factors.empty());
    ASSERT_EQ(out.forecast.size(), 5U);
    for (const auto& row : out.forecast) {
        EXPECT_FALSE(row.calibrated.has_value());
    }
    ASSERT_EQ(out.labs.size(), 4U);
    EXPECT_EQ(out.usable_count, 4U);
}

TEST(calibration_excludes_zero_capped_and_future_labs) {
    const auto catalog = hrt::all_drugs();
    hrt::Vault vault{};
    vault.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto resolved = hrt::resolve_doses(vault.doses, catalog).value();
    const auto future_lab = synthetic_lab(2, hrt::Analyte::testosterone, kT0 + 5 * kDay + 1,
                                         resolved, hrt::Fp::one());
    vault.labs = {hrt::LabResult{1, hrt::Analyte::testosterone, 0, "pg/mL",
                                 hrt::Instant{kT0 + kDay}},
                  future_lab};
    const auto copy = vault;
    const auto request = make_request(hrt::Analyte::testosterone, "exposure", kT0,
                                      kT0 + 5 * kDay, kDay);
    const auto zero = hrt::run_calibration(vault, catalog, request);
    ASSERT_TRUE(zero.ok());
    const auto& out = zero.value();
    EXPECT_FALSE(out.accepted);
    EXPECT_EQ(out.ignored_after_to, 1U);
    ASSERT_EQ(out.labs.size(), 1U);
    EXPECT_EQ(out.labs[0].status, hrt::CalibrationLabStatus::excluded);
    EXPECT_EQ(out.labs[0].reason, "measured value is zero");
    EXPECT_TRUE(vault == copy);

    hrt::Vault huge{};
    huge.doses.push_back({1, "testosterone_cypionate_im",
                          std::numeric_limits<std::int64_t>::max(), hrt::Instant{kT0}});
    huge.labs.push_back(hrt::LabResult{1, hrt::Analyte::testosterone, 10000, "pg/mL",
                                       hrt::Instant{kT0 + kDay}});
    const auto capped = hrt::run_calibration(huge, catalog, request);
    ASSERT_TRUE(capped.ok());
    ASSERT_EQ(capped.value().labs.size(), 1U);
    EXPECT_EQ(capped.value().labs[0].status, hrt::CalibrationLabStatus::excluded);
    EXPECT_EQ(capped.value().labs[0].reason, "model prediction saturates");
    EXPECT_TRUE(capped.value().labs[0].prior.capped);

    hrt::Vault two{};
    two.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto resolved_two = hrt::resolve_doses(two.doses, catalog).value();
    two.labs.push_back(synthetic_lab(1, hrt::Analyte::testosterone, kT0 + 2 * kDay,
                                     resolved_two, hrt::Fp::one()));
    two.labs.push_back(synthetic_lab(2, hrt::Analyte::testosterone, kT0 + 5 * kDay,
                                     resolved_two, hrt::Fp::one()));
    const auto two_copy = two;
    const auto ke = hrt::run_calibration(
        two, catalog,
        make_request(hrt::Analyte::testosterone, "exposure-ke", kT0, kT0 + 5 * kDay, kDay));
    ASSERT_TRUE(ke.ok());
    EXPECT_FALSE(ke.value().accepted);
    EXPECT_EQ(ke.value().method, hrt::CalibrationMethod::exposure_ke);
    EXPECT_EQ(ke.value().refusal_reason, "requires at least 4 usable labs; found 2");
    EXPECT_TRUE(two == two_copy);
}

TEST(calibration_validates_request_and_warns_at_bounds) {
    const auto catalog = hrt::all_drugs();
    hrt::Vault vault{};
    vault.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto request = make_request(hrt::Analyte::testosterone, "exposure", kT0,
                                      kT0 + 5 * kDay, kDay);
    auto bad_method = request;
    bad_method.method_id = "auto";
    const auto bad_method_result = hrt::run_calibration(vault, catalog, bad_method);
    ASSERT_FALSE(bad_method_result.ok());
    EXPECT_EQ(bad_method_result.error().code, hrt::ErrorCode::invalid_argument);
    EXPECT_TRUE(bad_method_result.error().message.find("unknown calibration method: auto") !=
                std::string::npos);

    auto bad_analyte = request;
    bad_analyte.analyte = hrt::Analyte::prolactin;
    const auto bad_analyte_result = hrt::run_calibration(vault, catalog, bad_analyte);
    ASSERT_FALSE(bad_analyte_result.ok());
    EXPECT_EQ(bad_analyte_result.error().code, hrt::ErrorCode::unsupported);
    EXPECT_EQ(bad_analyte_result.error().message,
              "analyte has no calibration model: prolactin");

    auto bad_rows = request;
    bad_rows.max_rows = 0;
    const auto bad_rows_result = hrt::run_calibration(vault, catalog, bad_rows);
    ASSERT_FALSE(bad_rows_result.ok());
    EXPECT_EQ(bad_rows_result.error().code, hrt::ErrorCode::out_of_range);

    hrt::Vault extreme{};
    extreme.doses.push_back({1, "testosterone_cypionate_im", 200000, hrt::Instant{kT0}});
    const auto resolved = hrt::resolve_doses(extreme.doses, catalog).value();
    const hrt::Fp low_s = hrt::Fp::from_ratio(1, 10);
    std::uint64_t id = 1;
    for (const int day : {2, 5, 9}) {
        extreme.labs.push_back(synthetic_lab(id++, hrt::Analyte::testosterone,
                                             kT0 + day * kDay, resolved, low_s));
    }
    const auto bound = hrt::run_calibration(extreme, catalog, request);
    ASSERT_TRUE(bound.ok());
    EXPECT_TRUE(bound.value().accepted);
    ASSERT_EQ(bound.value().factors.size(), 1U);
    const hrt::Fp min_factor = hrt::factor_from_log2(hrt::Fp::from_int(-2));
    const hrt::Fp max_factor = hrt::factor_from_log2(hrt::Fp::from_int(2));
    EXPECT_TRUE(bound.value().factors[0].estimate >= min_factor);
    EXPECT_TRUE(bound.value().factors[0].estimate <= max_factor);
    EXPECT_TRUE(bound.value().bound_warning);
}
