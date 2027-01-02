# Phase B PK/PD Evolution Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add schema 4 physiology profile fields, SHBG/albumin lab recording, and opt-in fixed-point PK/PD prediction (`hrt forecast --pd`) with endogenous testosterone, dynamic SHBG, and free/bioavailable hormones.

**Architecture:** Schema 4 extends the vault profile and lab analyte allowlist with migration from schemas 1-3. New header-only fixed-point modules under `include/hrt/pd/` implement the Khairullah age baseline, HPG/SHBG state integration, Södergård/Vermeulen free-hormone binding, and the PD forecast builder. The CLI adds `profile update` and `forecast --pd`; the default forecast stays byte-identical.

**Tech Stack:** C++20 header-only library, fixed-point `Fp`/`i128` only, C11 crypto unchanged, CLI `src/cli/`, CMake presets, custom test harness.

**Spec:** `docs/superpowers/specs/2027-01-01-journal-catalog-pkpd-inference-design.md` (sections B1-B2).

## Global Constraints

- No `float` or `double` anywhere in prediction, PD math, parsing, storage, or rendering; use `Fp`/`i128` and saturating arithmetic.
- Schema 4 encode always; schema 1-3 decode defaults (`gonadectomy=none`, `baseline_testosterone_pg_ml=0`) and migrate on next save. Old schemas reject `shbg`/`albumin` labs as corrupt data.
- PD constants and age baseline are documented in `docs/pk/pkpd.md` and `docs/pk/age_testosterone.md`; all are population model assumptions, not individual truth or dose advice.
- Standard `hrt forecast` output stays byte-identical when `--pd` is absent (except version/catalog changes already committed).
- Every output containing model levels ends with `Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.`
- No runtime network calls; all formulas/constants/evidence are local.
- Fixed-point saturation never wraps; inputs/errors keep existing exit codes.

## Review Focus

1. **Schema 4 migration and strictness** (schema 1-3 profiles/labs, new fields missing/extra/wrong types, shbg/albumin in old schemas): decode defaults safely, reject malformed data, encode schema 4, sealed vaults keep everything. Tests in Tasks 1-2.
2. **Baseline and gonadectomy edge cases** (ages below 6.5/above 18.5, profile override, hysterectomy-only vs complete gonadectomy, no doses): clear extrapolation flags/floor behavior, no negative/overflow, deterministic warnings. Tests in Tasks 3-4.
3. **Warm-up/dose-grid accuracy** (no E2 doses, old doses beyond 30 days, doses between large output steps, output step not aligned to 1 hour, tracked-only doses): state starts correctly and internal hourly integration does not skip doses. Tests in Tasks 3-4.
4. **Free/bioavailable binding numerical safety** (zero/huge hormones, zero/absent SHBG/albumin labs, saturation): monotone fixed-point solution stays bounded and matches analytic reference values within tolerance. Tests in Tasks 3-4.
5. **Default forecast compatibility and safety** (no `--pd`, labs overlay, tracked-only note, exact disclaimer last): existing output unchanged and PD table/warnings never replace the standard table or drop the disclaimer. Tests in Tasks 4-5.

---

### Task B1: Schema 4 profile physiology and SHBG/albumin analytes

**Files:**
- Modify: `include/hrt/model/profile.h`, `include/hrt/drugs/common/analyte.h`, `include/hrt/model/lab_result.h`, `include/hrt/store/vault.h`, `include/hrt/store/vault_codec.h`
- Test: `tests/unit/model/profile_test.cpp` (create if absent), `tests/unit/model/lab_result_test.cpp`, `tests/unit/store/vault_codec_test.cpp`, `tests/unit/store/vault_io_test.cpp`, `tests/unit/app/vault_session_test.cpp`

**Interfaces:**
- Produces: `enum class Gonadectomy { none, hysterectomy_only, gonadectomy }`, `parse_gonadectomy`, `to_string(Gonadectomy)`, `Profile{direction, age_years, height_mm, weight_g, Gonadectomy gonadectomy{Gonadectomy::none}, std::int64_t baseline_testosterone_pg_ml{0}}`; Analyte `shbg`, `albumin`; `canonical_lab_unit(shbg)="nmol/L"`, `(albumin)="g/dL"`; `kVaultSchema=4`.

- [ ] Write failing tests for Gonadectomy parse/validate/defaults, profile override range, SHBG nmol/L 2 decimals, albumin g/dL direct and g/L exact ×0.1 conversion with excess-digit rejection, schema 3 decode with empty defaults, schema 4 round-trip/encode exact keys, strict schema 4 profile/analyte rejection, and schema <=3 rejecting shbg/albumin labs.
- [ ] Run targeted tests and confirm failure.
- [ ] Update profile, analyte, lab_result, vault schema and codec migration; update existing schema expectations/tests.
- [ ] Run targeted tests and confirm pass; commit `feat(pkpd): add schema 4 physiology profile and binding labs`.
- [ ] Run full debug ctest before moving to Task B2.

### Task B2: Profile update/show CLI

**Files:**
- Modify: `src/cli/commands/profile.cpp`, `src/cli/dispatch.cpp`, `README.md`
- Test: `tests/integration/profile_cli_test.cpp` (create), update existing CLI profile output tests.

**Interfaces:**
- Produces: `cmd_profile_update`; flags `--gonadectomy <none|hysterectomy_only|gonadectomy>`, `--baseline-testosterone <value> --unit <pg/mL|ng/dL|ng/mL>`; `profile show` adds `Gonadectomy: ...` and `Baseline testosterone: <value> pg/mL | not set`.

- [ ] Write failing integration tests for update gonadectomy only, baseline with unit conversion, clearing baseline with 0 pg/mL, missing unit/unknown values, save/read-back, sealed vault unchanged behavior, and profile show defaults.
- [ ] Run tests to verify failure.
- [ ] Implement profile update handler and dispatch/usage; print `Updated profile.` plus changed fields; update README quickstart.
- [ ] Run targeted tests and confirm pass; run full debug ctest; commit `feat(pkpd): add profile physiology update command`.

### Task B3: Fixed-point PD math core

**Files:**
- Create: `include/hrt/pd/age_baseline.h`, `include/hrt/pd/binding.h`, `include/hrt/pd/dynamics.h`
- Test: `tests/unit/pd/age_baseline_test.cpp`, `tests/unit/pd/binding_test.cpp`, `tests/unit/pd/dynamics_test.cpp`; add to `CMakeLists.txt`.

**Interfaces:**
- `AgeTestosteroneBaseline age_testosterone_baseline(std::uint16_t age_years)` with `testosterone_pg_ml`, `age_extrapolated`.
- `Fp fp_sqrt(Fp x)`; `struct FreeBioHormone { Fp free_pg_ml; Fp bioavailable_pg_ml; }`; `Result<FreeBioHormone> free_bioavailable_e2(Fp total_pg_ml, Fp shbg_nmol_l, Fp albumin_g_l)`; `Result<FreeBioHormone> free_bioavailable_t(Fp total_pg_ml, Fp shbg_nmol_l, Fp albumin_g_dl)`.
- `struct ShbgRouteConcentrations { Fp oral_pg_ml; Fp parenteral_pg_ml; };` `Fp hpg_target(Fp effective_e2_pg_ml)`, `Fp step_hpg(Fp r, Fp effective_e2_pg_ml, std::int64_t dt_seconds)`, `Fp shbg_target(ShbgRouteConcentrations c, Fp total_t_pg_ml)`, `Fp step_shbg(Fp s, Fp target, std::int64_t dt_seconds)`.

- [ ] Write failing tests for Khairullah midpoints/clamps/interpolation, gonadectomy floor constant, HPG step-exact decay, SHBG route mix and T suppression, fixed-point sqrt, analytic E2 mass-action and Vermeulen T values within tolerance, zero/huge/saturation safety.
- [ ] Run tests to verify failure.
- [ ] Implement fixed-point modules with exact rational constants from `docs/pk/pkpd.md` and `docs/pk/age_testosterone.md`.
- [ ] Run targeted tests and confirm pass; run full debug ctest; commit `feat(pkpd): add fixed-point physiology equations`.

### Task B4: PD forecast builder and CLI `--pd`

**Files:**
- Create: `include/hrt/pd/pd_forecast.h`, `src/cli/render/pd_table.h`, `src/cli/render/pd_table.cpp`
- Modify: `src/cli/commands/forecast.cpp`, `src/cli/dispatch.cpp`, `CMakeLists.txt`
- Test: `tests/unit/pd/pd_forecast_test.cpp`, `tests/integration/cli_test.cpp` (or new `tests/integration/pd_cli_test.cpp`).

**Interfaces:**
- `struct PdForecastRequest { Instant from; Instant to; Duration step; std::size_t max_rows{10000}; };` `struct PdRow { Instant at; Fp shbg_nmol_l, e2_free_pg_ml, e2_bio_pg_ml, t_total_pg_ml, t_free_pg_ml, t_bio_pg_ml; };` `struct PdOutcome { std::vector<PdRow> rows; bool age_extrapolated; bool baseline_from_profile; };`
- `Result<PdOutcome> build_pd_forecast(const Profile&, std::span<const DoseEvent>, std::span<const LabResult>, std::span<const DrugSpec* const>, const PdForecastRequest&, Fp rho = Fp::one(), Fp aa = Fp::one());`
- Forecaster tracks internal states from `t0` with steps `min(1h, remaining)`, warm-up cap 30 days, samples rows at exact times, uses latest SHBG/albumin labs <= time for binding else dynamic S/default albumin.

- [ ] Write failing unit tests for no doses/baseline, warm-up cap and dose inside large output step, hour-boundary state at exact row time, dynamic SHBG route mix, gonadectomy floor, profile baseline override, SHBG/albumin lab overrides, saturation, and request validation.
- [ ] Write failing integration tests for `forecast --pd` table/warnings/disclaimer, tracked-only note retained, default forecast unchanged, and error cases.
- [ ] Run tests to verify failure.
- [ ] Implement PD forecast builder and renderer; add `--pd` flag routing without changing default path.
- [ ] Run targeted tests and confirm pass; update docs (`data-and-crypto.md` schema 4, `pk-model.md`, `README.md`, `architecture.md`, open questions); run full debug ctest; commit `feat(pkpd): add opt-in fixed-point pd forecast`.

### Task B5: Phase B verification

**Files:**
- Modify: `docs/plan/README.md` (status/verification notes only), optionally `docs/pk/pkpd.md`/`age_testosterone.md` corrections.

- [ ] Run `cmake --preset linux-debug && cmake --build --preset linux-debug --target hrt_cli hrt_tests` and full debug ctest.
- [ ] Run `grep -RInE '\b(float|double)\b' include/hrt/pd include/hrt/model/profile.h include/hrt/model/lab_result.h include/hrt/drugs/common/analyte.h src/cli/commands/profile.cpp src/cli/commands/forecast.cpp src/cli/render/pd_table.*`; inspect hits (none expected in new code).
- [ ] Run `bash tools/verify.sh` if required by phase gate and record results; fix any failures.
- [ ] Mark Phase B verification in `docs/plan/README.md` and commit `docs(pkpd): record Phase B verification`.
