# Phase C Blood-Test Import and Advanced Inference Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add offline blood-test CSV import and four deterministic calibration methods (`hybrid-mipd`, `ekf`, `ou-kalman`, `full-bayes`) with optional PD model (`--pd`), while keeping all displayed prediction curves fixed-point and the existing `exposure`/`exposure-ke` methods unchanged.

**Architecture:** CSV parsing lives in a small pure module under `include/hrt/app/csv` or `include/hrt/io` plus `lab import` CLI. New floating-point inference code is isolated under `include/hrt/infer/` (the only allowed place for `double`, never `float`); the app layer converts between fixed-point predictions and inference observations and quantizes time-varying log corrections into fixed-point multipliers. All displayed curves and reports remain fixed-point/read-only. PD calibration extends the `pd` prediction builder with latent `rho`/`aa` scaling.

**Tech Stack:** C++20 header-only library, C11 crypto unchanged, fixed-point `Fp` for prediction/display, `double` only in `include/hrt/infer/`, CLI `src/cli/`, CMake presets, custom tests.

**Spec:** `docs/superpowers/specs/2027-01-01-journal-catalog-pkpd-inference-design.md` (sections C1-C2).

## Global Constraints

- The only `double`/`float` allowed is `double` inside `include/hrt/infer/`; no `float` anywhere, no doubles in displayed model levels or storage. Everything else uses `Fp`/`i128` only.
- Fully offline runtime: CSV import reads a local file argument only; no network APIs, downloads, or telemetry.
- CSV import is all-or-nothing: any bad row/quoting/encoding/header/row count rejects with a line-numbered error and no vault change; success appends all labs and saves once.
- Existing `exposure`/`exposure-ke` math/output and standard forecast/calibration behavior stay unchanged except documented new option/error text and version.
- No silent method/model default or fallback; all six method IDs list on missing/unknown method; `--pd` rejected for fixed methods with `--pd is not supported by method <id>`.
- Valid refusals exit 0 with prior curve and measurements; invalid args/inputs use existing exit codes; calibration never writes vault/doses/labs; exact disclaimer is last.
- PD latent factors under `full-bayes --pd` are non-diagnostic/non-causal bounded model factors, never receptor diagnoses or drug-effect proof.

## Review Focus

1. **Malformed/unusual CSV input** (quoted commas/escaped quotes, CRLF, blank lines, UTF-8/BOM, wrong columns, excess precision, >10000 rows, invalid row late in file): reject whole import with line number and byte-identical vault; valid order/ids preserved. Tests in Task C1.
2. **Numerical robustness and isolation** (near-zero/negative predictions, saturated/capped predictions, same-time labs, bound optima, singular Hessian, non-finite values, huge/small observations): deterministic bounded outcomes/refusals, no NaN/Inf reaching output, fixed-point curve multiplication saturates safely, float isolation grep passes. Tests in Tasks C2-C4.
3. **Method/model selection and minimum-data refusals** (missing/unknown method, wrong `--pd`, insufficient labs/clusters, PD T vs E2 minima, fewer than 2 post-AA labs, uninformative data): explicit usage errors or exit-0 refusal with correct reasons, no fallback or wrong-method fit. Tests in Tasks C3-C5.
4. **Full-bayes PD latent rules** (rho always for PD T; aa inclusion only with exposure before latest usable lab and >=2 usable labs after earliest AA dose; gonadectomy floor multiplied by aa; omitted-aa notes): estimates/intervals and notes match rules, non-diagnostic caveats present. Tests in Tasks C3-C5.
5. **Time-varying correction rendering and read-only safety** (OU-Kalman/full-bayes drift at rows/labs, prior vs calibrated values, accepted/refused vault bytes unchanged plaintext/sealed, deterministic repeat, disclaimer/advisory wording): displayed curves equal fixed-point base x quantized fixed-point correction, reports keep contract, vault never changes. Tests in Tasks C4-C6.

---

### Task C1: Offline CSV lab import

**Files:**
- Create: `include/hrt/app/lab_csv.h` (pure parser), `src/cli/commands/lab.cpp` (extend `lab import`), renderer if needed.
- Modify: `src/cli/dispatch.cpp`, `CMakeLists.txt`.
- Test: `tests/unit/app/lab_csv_test.cpp`, `tests/integration/lab_cli_test.cpp` or new `lab_import_cli_test.cpp`.

- [ ] Write failing unit tests for exact header `analyte,value,unit,at`, RFC4180 quoting/escaped quotes, CRLF/LF, blank lines ignored, line-numbered errors, precision/unit conversion, duplicate rows allowed, 1 and 10000 row limits, invalid UTF-8/BOM/extra/missing columns.
- [ ] Write failing integration tests for all-or-nothing failure (plaintext + own sealed bytes unchanged), success ids in file order and one save, existing data untouched, password flow, no network.
- [ ] Implement pure parser and `lab import <file>` command saving once atomically.
- [ ] Run targeted tests then full debug ctest; commit `feat(import): add offline lab csv import`.

### Task C2: Inference core utilities (double-isolated)

**Files:**
- Create under `include/hrt/infer/`: `constants.h`, `matrix.h` (symmetric linear solve/Cholesky/logdet), `field.h` (21-knot log clearance field interpolation), `optimize.h` (deterministic Gauss-Newton/coordinate helpers), `stats.h` (normal/Student-t/Laplace/mixture quantiles), `predict.h` (double mirror of standard/PD prediction with s/k/rho/aa).
- Test: `tests/unit/infer/*_test.cpp`; CMake entries with `-Iinclude` only (no special float flags).

- [ ] Write failing tests for constants/bounds/log-ranges, matrix solve/Cholesky/logdet singular handling, clearance field interpolation/clamps, normal/student-t/logpdf, Gaussian-mixture quantiles via bisection, clamp bounds.
- [ ] Implement only deterministic double math in `include/hrt/infer/`; mirror canonical prediction formulas and compare against fixed-point predictor within tolerance in tests.
- [ ] Run targeted tests; verify `grep -RInE '\b(float|double)\b'` outside infer finds no new float/double and no float anywhere. Commit `feat(infer): add isolated double inference utilities`.

### Task C3: Four inference method evaluators

**Files:**
- Create: `include/hrt/infer/mipd.h`, `ekf.h`, `ou_kalman.h`, `full_bayes.h`
- Modify/extend fit registry metadata only as needed (do not alter exposure/exposure-ke math).
- Test: `tests/unit/infer/mipd_test.cpp`, `ekf_test.cpp`, `ou_kalman_test.cpp`, `full_bayes_test.cpp`.

**Interfaces:** evaluator inputs contain observations/times/prediction callback and bounds; outputs contain factor estimates (log) + 90% intervals, hypothesis weights/notes, time-varying log correction callbacks/reference line, or refusal reason. Exact names chosen in this task and consumed by C4.

- [ ] Write failing tests for each method: deterministic repeat; synthetic recovery; minimum lab/cluster refusals; bound warnings; width rule; OU continuity/decay/variance; full-bayes log-likelihood/Laplace/mixture; no dead Gaussian branch; PD latent rules.
- [ ] Implement methods exactly per spec constants/equations.
- [ ] Run targeted tests; full debug ctest; commit `feat(infer): add hybrid-mipd ekf ou-kalman and full-bayes evaluators`.

### Task C4: Calibration app pipeline for new methods and PD latent factors

**Files:**
- Modify: `include/hrt/app/calibration.h` (method registry dispatch, model option, new outcomes/corrections), `include/hrt/pd/pd_forecast.h` (rho/aa scaling hooks), `include/hrt/fit/registry.h` (metadata for six IDs/models).
- Test: `tests/unit/app/calibration_advanced_test.cpp`, extend PD tests.

- [ ] Write failing tests for method selection/metadata, fixed-method `--pd` rejection, standard vs PD predictions/usability (pre-dose T usable under --pd), cluster rules, synthetic recovery, refusals, vault read-only, quantized fixed-point row corrections, PD latent inclusion/omission notes/width rules.
- [ ] Implement shared candidate/usability pipeline, new method dispatch, PD prediction with rho/aa, time-varying quantized correction, report intervals/weights/notes.
- [ ] Run targeted tests; full debug ctest; commit `feat(infer): wire advanced calibration methods and pd latent factors`.

### Task C5: Calibrate CLI, reports, and version 0.1.0

**Files:**
- Modify: `src/cli/commands/calibrate.cpp`, `src/cli/render/calibration_report.cpp/.h`, `src/cli/dispatch.cpp`, `CMakeLists.txt`, `include/hrt/version.h`, version/CLI tests, `README.md`.
- Test: `tests/integration/calibration_cli_test.cpp` (extend/new).

- [ ] Write failing CLI tests for all six method IDs/help text, `--pd` acceptance/rejection, accepted/refused reports (standard + PD), posterior weights/notes/caveats/disclaimer last, read-only plaintext+sealed bytes unchanged, deterministic output, no dose advice, version 0.1.0.
- [ ] Implement CLI options and report rendering; bump version and update tests/docs.
- [ ] Run targeted tests; full debug ctest; commit `feat(infer): add advanced calibration cli and version 0.1.0`.

### Task C6: Documentation, offline/float audits, verification, review prep

**Files:**
- Update: `docs/pk/calibration.md`, `docs/pk/pkpd.md`, `docs/plan/{data-and-crypto,pk-model,open-questions,architecture,README}.md`, `README.md`.
- Modify: `docs/plan/README.md` only for final status/verification.

- [ ] Document all method constants/assumptions/limitations, CSV format, schema migration/offline runtime, PD latent caveats, and update status table; record version 0.1.0.
- [ ] Run no-float isolation grep (only `include/hrt/infer/` may contain `double`, no `float`), no-network grep, debug full ctest, and `bash tools/verify.sh` all presets; fix failures.
- [ ] Commit docs/verification changes and prepare final whole-branch review per project process.
