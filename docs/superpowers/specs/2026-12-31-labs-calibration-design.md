# Labs and bounded calibration — design

Date: 2026-12-31
Status: proposed for 0.0.3

## Intent and why

0.0.3 lets a person record blood-test results in the vault, see their measured
estradiol or testosterone against the population forecast at the exact
collection times, and optionally calibrate the forecast to their own recorded
measurements with a small, bounded, deterministic model adjustment.

The population model is deliberately fixed and does not claim to represent one
person. Blood tests are sparse, collection timing and dose records may be
imperfect, and the one-compartment model has no endogenous testosterone
baseline. Calibration must therefore be modest, regularised toward the
population curve, explicit about uncertainty, and willing to refuse.

The user asked for more than one calibration algorithm to be selectable rather
than hiding one method behind a default. 0.0.3 ships two bounded methods:

- `exposure`: one multiplicative exposure factor.
- `exposure-ke`: an exposure factor plus an elimination-rate (half-life)
  multiplier.

Both are bounded and regularised. Neither is a general PK parameter fit.

## Goals

- Record labs with analyte, value, unit, and collection time; convert supported
  units exactly using integer arithmetic.
- Persist labs in the vault in every storage mode, with backward-compatible
  migration from schema 1 and strict validation.
- Overlay estradiol and testosterone labs on `hrt forecast` at their exact
  collection times, without changing the forecast table when no labs exist.
- Provide `hrt calibrate --analyte ... --method ...` with both methods available
  by explicit selection and no silent fallback.
- Show prior curve, calibrated curve (when accepted), measured points, factor
  estimates with 90% intervals, priors/bounds, and a data-quality statement.
- Refuse when there are too few usable measurements, when a method's factors
  are not identifiable from the data, or when numerical range/saturation makes
  the data unusable; on refusal still show the population curve and measured
  points.
- Never modify stored doses or labs, and always show the no-advice disclaimer.

## Non-goals

- No dosing advice, dose suggestions, or automatic dose changes.
- No lab interpretation guide or reference ranges (0.0.6).
- No fitting of prolactin, progesterone, LH, or FSH to the estradiol/testosterone
  models; they are recorded and listed only.
- No unconstrained or many-parameter PK fitting, no multi-compartment model,
  no endogenous hormone baseline, and no new population PK parameters.
- No calibration persistence: the chosen method and fit are not written to the
  vault and are not reused by `hrt forecast`.
- No lab import from external systems, no journal support, no export changes.
- No claiming that a calibrated curve is a person's true level or a clinical
  confidence interval.

## Anti-goals

- A single "true level" output.
- Silently picking, defaulting to, or falling back to another calibration
  method.
- Presenting a factor estimate without its prior, bounds, and uncertainty.
- Refusing with only an error message while hiding the population model and
  measurements.
- Changing stored doses or lab values from calibration.
- Floating-point arithmetic in model or calibration code.
- Extrapolating a factor outside its declared bounds.

## Constraints

- Header-only C++20 library under `include/hrt/`, C11 crypto unchanged, CLI under
  `src/cli/`, no third-party runtime dependencies.
- Deterministic integer-only arithmetic (`Fp`/`i128`); no `float` or `double`.
- Vault JSON numbers remain integers only; strict codec; unknown newer schemas
  rejected; writes remain atomic.
- Sealed storage modes carry the full vault document, so labs live inside the
  existing encrypted/enveloped payload and require no new sealed format.
- Existing commands and output stay unchanged when no labs are present.
- Every output that mentions model-estimated levels ends with the exact
  disclaimer:
  `Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.`
- Calibration is read-only with respect to the vault file and all stored
  records.

## Approaches considered

### A. Single exposure factor only

One factor scales predicted concentration for the selected analyte. Simple,
strongly regularised, and usually identifiable from two measurements. It cannot
change the shape of a curve (peak timing or half-life), so it cannot represent
an elimination-rate difference.

### B. Exposure factor plus elimination-rate multiplier

Adds a second bounded factor that scales `ke` for the drugs contributing to the
selected analyte. It can adjust half-life and curve shape, but needs more
measurements spanning different times and has a higher risk of an
unidentifiable ridge. Reporting marginal intervals per factor is essential.

### Chosen approach: ship both as explicit selectable methods

The user asked to let users choose between algorithms. Both methods share the
same lab model, prior/refusal policy, fixed-point grid machinery, output
contract, and safety rules. The method ID is required on the command line; an
unknown or omitted method is an error listing the available IDs. There is no
default and no fallback. This keeps each method's assumptions visible while
allowing future methods to be added to the same registry without a vault schema
change.

We do not ship a generic optimizer CLI or arbitrary factor count. Those would
be harder to explain and easier to overfit than the two bounded methods.

## Labs data model and vault schema

### Analytes and units

Extend the existing analyte enum from `estradiol` and `testosterone` to also
recognise `progesterone`, `prolactin`, `lh`, and `fsh`. Analyte CLI names are
lowercase as listed. No aliases are required.

Labs store a canonical integer value in hundredths of the canonical unit for
that analyte:

| Analyte | Accepted input units | Exact conversion to canonical hundredths | Canonical storage unit |
|---|---|---|---|
| `estradiol` | `pg/mL` | value × 100 (up to 2 decimals) | `pg/mL` |
| `testosterone` | `pg/mL` | value × 100 (up to 2 decimals) | `pg/mL` |
| `testosterone` | `ng/dL` | value × 1000 = × 10 pg/mL × 100 (up to 3 decimals) | `pg/mL` |
| `testosterone` | `ng/mL` | value × 100000 = × 1000 pg/mL × 100 (up to 5 decimals) | `pg/mL` |
| `progesterone` | `ng/mL` | value × 100 (up to 2 decimals) | `ng/mL` |
| `prolactin` | `ng/mL` | value × 100 (up to 2 decimals) | `ng/mL` |
| `lh` | `mIU/mL` | value × 100 (up to 2 decimals) | `mIU/mL` |
| `fsh` | `mIU/mL` | value × 100 (up to 2 decimals) | `mIU/mL` |

Rules:

- Parse with the existing exact scaled-decimal parser using the decimal count
  implied by the multiplier; reject excess nonzero fractional digits rather
  than rounding. Trailing zero extra digits remain accepted as elsewhere.
- Units are matched case-insensitively and stored in the canonical spelling
  shown above. An unsupported unit for the analyte is rejected.
- Testosterone `ng/dL` × 10 to `pg/mL` is exact by construction; e.g.
  550 ng/dL becomes 5500.00 pg/mL (550000 hundredths).
- Stored canonical values allow zero (`0` is a recorded result) but not
  negative. Maximum canonical hundredths is
  `kPgMlSaturatedHundredths - 1` (`214748364799`), keeping modeled labs just
  below the forecast saturation sentinel. Out-of-range input is rejected.
- Collection time is required and validated as an `Instant`.
- Calibration only fits estradiol and testosterone. Other analytes are
  recordable and listable in their own canonical units.

### Lab record

Add a vault-level lab record with:

- `id`: unique positive integer among current records, allocated as max
  existing id + 1 with overflow check (same behavior as dose ids; removing the
  highest id makes that id available again). No persisted high-water counter.
- `analyte`: one of the six analyte names.
- `value_hundredths`: canonical integer value.
- `unit`: canonical unit for the analyte.
- `at`: collection `Instant`.

No dose snapshot is stored with a lab. Calibration always uses the vault's
current recorded dose history when predicting; this makes the effect of editing
or adding dose records explicit and avoids stale snapshots.

### Schema 2 and migration

Bump the vault document schema to 2. The document becomes:
`schema`, `profile`, `doses`, `labs`.

- Schema 1 documents have exactly the existing root keys and decode with an
  empty lab list.
- Schema 2 documents have exactly the four root keys; `labs` is required and
  may be an empty array.
- Encoding always writes schema 2. A schema 1 vault is therefore migrated on
  its next successful save.
- Each lab object has exactly `id`, `analyte`, `value_hundredths`, `unit`, `at`;
  strict integer checks, valid analyte/unit pairing, canonical unit spelling,
  value range, valid time, and unique ids are enforced on decode. Extra or
  missing keys and unknown schemas are rejected as corrupt data.
- Unknown newer schemas continue to fail closed. Old binaries will reject
  schema 2, as expected by the existing vault rules.
- Sealed/own/GPG modes continue to wrap the whole vault document; tests cover
  labs surviving open/save in at least one sealed mode and plaintext.

## CLI behavior

### Lab commands

Add `hrt lab add`, `hrt lab list`, `hrt lab remove <lab-id>`, using the same
vault session/password/save patterns as the dose commands:

- `hrt lab add --analyte <name> --value <decimal> --unit <unit> --at <ISO-8601>`
  - All four options required; no extra options/positionals.
  - Validates analyte, unit/conversion/value precision, and time.
  - Allocates the next lab id, appends, saves, and prints a confirmation that
    includes the id and canonical value/unit (for example
    `Added lab 1: testosterone 5500.00 pg/mL at ...`).
- `hrt lab list`
  - Prints a padded table with ID, collection time (UTC), analyte, and
    canonical value with unit; prints `No labs recorded.` when empty.
  - Values are formatted with an integer-only formatter to two decimals for
    all canonical units; modeled units use the same `x.xx pg/mL` shape as
    forecast.
- `hrt lab remove <lab-id>`
  - Parses a positive integer id, reports not found if absent, removes and
    saves, prints `Removed lab <id>.`; no lab/dose cross-effects.
- `lab add/list/remove` require opening the vault (decrypted in memory). They
  write only their own mutation via the existing atomic save path.

### Forecast overlay

`hrt forecast` keeps its population forecast table unchanged. After the table,
if there are estradiol or testosterone labs with collection time in the
inclusive `[from, to]` window, print a separate measured-points section at the
labs' exact collection times (not snapped to forecast steps):

```
Measured labs in range
TIME (UTC)  ANALYTE      MEASURED      PRIOR MODEL
...
```

- Rows are sorted by collection time then lab id.
- MEASURED and PRIOR MODEL are both in pg/mL and use the forecast saturation
  formatting; the prior model is evaluated at the exact lab time from the
  recorded doses with the same Bateman summation and saturation behavior as
  the forecast.
- Only modeled analytes (estradiol/testosterone) appear here. Non-modeled labs
  remain visible via `hrt lab list`.
- If there are no modeled labs in the window, output is byte-for-byte unchanged
  from today (important for existing tests).
- The same exact disclaimer remains at the end, after any overlay section.

### Calibrate command

Add read-only command:

```
hrt calibrate --analyte <estradiol|testosterone> --method <exposure|exposure-ke>
              --from <ISO-8601> --to <ISO-8601> --step <duration>
```

- All options required. `--method` must be one of the registered ids; missing
  or unknown method is an argument/usage error listing both ids, with no
  default and no fallback. Non-modeled analyte is rejected with a clear error.
- Opens the vault session only to decrypt/read in memory. It never calls the
  save path; vault file bytes, doses, and labs remain unchanged on both
  acceptance and refusal.
- Candidate labs are all labs for the selected analyte with collection time
  `<= --to` (including labs earlier than `--from`). Labs after `--to` are
  ignored and counted in the data-quality statement. Forecast comparison rows
  cover the requested `from..to` step grid with the existing row limit/range
  validation.
- Output always includes, in this order:
  1. header naming analyte and method;
  2. method assumptions: factors, bounds, log2 priors, observation error;
  3. fit summary or refusal line (`Calibration refused: <reason>`), including
     estimate and 90% marginal intervals when accepted, or refusal reason when
     refused; bound-touch warning when applicable;
  4. prior-vs-calibrated step table over the requested window (PRIOR column;
     CALIBRATED column only when accepted; on refusal only the prior curve);
  5. measured-labs table for candidate labs `<= --to`: time, measured value,
     model at collection time (prior; calibrated when accepted and computable),
     and status `used` or `excluded: <reason>`;
  6. data-quality statement with usable count, excluded/ignored counts and
     reasons, and uncertainty caveat;
  7. exact no-advice disclaimer, plus a line stating calibration does not
     change recorded doses or lab values.
- A valid refusal is a successful assessment: print the prior curve,
  measurements, and refusal reason, and exit 0. Invalid arguments, decrypt/IO
  errors, and range/max-row errors use the existing error exit codes.
- No advice language, no dose suggestion, and no change to stored data.

## Calibration design

### Shared model evaluation

Add a shared app-level predictor that sums Bateman contributions for one
analyte at an arbitrary instant, with optional multiplier overrides for
calibration (`s` on concentration, `k` on each contributing drug's `ke`).
Forecast, lab overlay, and calibration use the same summation/saturation logic
so they cannot disagree at the same timestamp. The population model and closed
form remain unchanged; calibration only applies multiplicative factors at
prediction time.

### Parameters, bounds, priors, observation model

Use log2-scale parameters `t = log2(factor)` so priors are symmetric
multiplicatively and no log function is needed: grid factors are computed as
`factor = fp_exp(t * ln(2))` using the existing fixed-point exponential. All
constants are `Fp` values; all arithmetic is deterministic fixed point.

Shared observation model:

- Relative error `sigma_obs = 0.30` against the measured value.
- For usable lab `j`, residual `e_j = (P_j(theta) - M_j) / (sigma_obs * M_j)`.
- Objective `Q(theta) = sum_j e_j^2 + prior terms`, with each residual
  magnitude clamped at 100 before squaring so extreme candidates cannot
  overflow; a candidate for which any usable-lab prediction is zero or
  saturated is invalid rather than scored.

| Method | Factors | Bounds | Prior (in t = log2 factor) | Grid |
|---|---|---|---|---|
| `exposure` | `s` scales predicted concentration for the selected analyte | `s in [0.25, 4]`, `t_s in [-2, 2]` | `t_s ~ N(0, 0.75^2)`, centered at 1x | 257 points, step 1/64 in t_s |
| `exposure-ke` | `s` as above; `k` multiplies `ke` of drugs contributing to selected analyte (`ke' = k*ke`), `ka`/`F`/`V`/`lag` unchanged | `s in [0.25, 4]`; `k in [0.5, 2]`, `t_k in [-1, 1]` | `t_s ~ N(0, 0.75^2)`; `t_k ~ N(0, 0.50^2)` | 257 x 65 points, step 1/64 in t_s, 1/32 in t_k |

Notes:

- `s` is a dimensionless concentration/exposure multiplier, equivalent to
  scaling inverse apparent volume or bioavailability at prediction time. `k`
  is a dimensionless elimination-rate multiplier; half-life is multiplied by
  `1/k`. For `exposure-ke`, changing `ke` changes both accumulation and peak
  shape through the existing Bateman kernel; it is an effective calibration
  factor, not a physiological estimate.
- Priors use named fixed-point sigmas (`0.75`, `0.50` log2 units) and are
  documented as conservative algorithm-based calibration assumptions informed
  by the large inter-individual variability in the PK evidence documents, not
  as new PK parameter estimates or clinical performance claims. Their 90%
  prior spans are about 0.43x-2.34x for `s` and 0.57x-1.77x for `k`.
- The grid is uniform in log2 space and includes both bounds. Nominal resolution
  is about 1.09% multiplicative for `s` and about 2.2% for `k` per step.
- Priors are truncated to the bounded grid; no candidate outside bounds is
  evaluated.

### Posterior, estimate, and uncertainty

For each valid grid candidate compute `Q`. Let `Q_min` be the minimum over the
grid.

- Estimate: candidate (or pair) with minimum `Q`.
- Grid weight: `w = fp_exp(-(Q - Q_min) / 2)`; at the best candidate weight is
  1, all weights are finite and nonnegative.
- Normalize weights and obtain marginal weights for each factor (for
  `exposure-ke`, sum the 2D grid over the other factor).
- Report the estimate plus central 90% marginal credible intervals from the 5th
  and 95th percentiles of the discrete normalized marginal weights. For
  `exposure-ke`, report separate marginal intervals for `s` and `k` and state
  they are marginal, not a joint region.
- Show factors and intervals as dimensionless multipliers with three decimal
  places (integer-only formatting). Also show bounds and prior settings in the
  header so the regularisation is visible.
- Posterior weights are a deterministic grid approximation under the stated
  relative-error model and priors; describe the interval as model-based
  uncertainty, not a clinical confidence interval.
- If an estimate or interval endpoint lies at a bound (or within one grid step
  of it), keep the fit but print a bound warning that the data may support
  values outside the bounded range. Do not extrapolate beyond the bound.

### Usable labs and exclusions

A candidate lab for the selected analyte (collection time `<= --to`) is usable
for fitting only when:

- measured value is positive (`value_hundredths > 0`);
- the prior model prediction at the collection time from recorded doses is
  positive and at least one canonical hundredth (`0.01 pg/mL`) and not capped;
- for at least one valid grid candidate, predictions for all usable labs stay
  positive and finite; invalid candidates are excluded from the grid.

Missing dose context therefore prevents calibration of that point: with no
recorded earlier dose producing a positive modeled level, the point is
excluded with an explicit reason (for example no modeled concentration from
recorded doses at collection time). Zero measured values and saturated
predictions are also excluded with reasons. Labs after `--to` are ignored and
counted. No doses or labs are modified to make a point fit.

Excluded labs remain visible in the measured-labs table and count in the
data-quality statement. Calibration never silently drops a lab without
reporting it.

### Refusal and identifiability rules

Refuse (show prior curve + measurements + reason, no factor estimates and no
calibrated curve) when any of these hold:

1. `exposure` has fewer than 2 usable labs. One point can be fit exactly with
   no residual degrees of freedom.
2. `exposure-ke` has fewer than 4 usable labs, or fewer than 2 distinct
   collection times among usable labs.
3. No valid grid candidate exists (for example all predictions saturate).
4. Any fitted factor's 90% marginal interval width exceeds 50% of its allowed
   t range: width > 2.0 log2 units for `t_s` (range 4), or width > 1.0 log2
   unit for `t_k` (range 2). The refusal reason names the factor, width, and
   limit.

The width check is the conservative identifiability test: sparse or
shape-uninformative data leave the posterior broad and are refused rather than
reported as a fit. Bound contact alone is not a refusal; it produces the bound
warning above unless another refusal rule applies.

### Method registry and extensibility

Define a small registry of calibration methods. Each descriptor carries its
id, display name, one-line description, minimum usable labs/time requirements,
parameter metadata (factor names, bounds, priors, grid), and an evaluator that
returns the shared outcome shape. The app layer selects by exact method id,
runs the shared candidate/usability pipeline, and asks the method to evaluate.
Adding a future method means adding a descriptor/evaluator and registering it;
the CLI and vault schema do not need per-method branches and the chosen method
is never stored in the vault.

No auto-selection, no hidden fallback, and no method-name aliases in 0.0.3.
`hrt help`/usage lists both ids and explains the difference briefly.

## Public library layout (proposed)

Subject to implementation-plan refinement:

- Extend `include/hrt/drugs/common/analyte.h` with the six analytes and names.
- Add a lab model header under `include/hrt/model/` for the lab record,
  unit-conversion table, validation, and canonical formatting.
- Extend `include/hrt/store/vault.h` and `vault_codec.h` for schema 2/labs and
  migration; no sealed format changes.
- Add a shared analyte-prediction helper in the app layer used by forecast,
  overlay, and calibration.
- Add calibration types/registration/evaluators under `include/hrt/fit/` and
  an app-level `run_calibration` entry point that is pure/read-only and returns
  an outcome containing accepted/refused state, estimates, intervals, curves,
  lab statuses, and data-quality information.
- Keep CLI parsing and rendering layers thin: new command files and renderers
  under `src/cli/`, with no solving in CLI code.

## Output examples

Illustrative shape only; exact column widths follow existing padded table
style:

```
$ hrt lab add --analyte testosterone --value 550 --unit ng/dL \
    --at 2026-01-14T08:00:00Z
Added lab 1: testosterone 5500.00 pg/mL at 2026-01-14T08:00:00Z

$ hrt forecast --from 2026-01-01T00:00:00Z --to 2026-01-15T00:00:00Z --step 1d
TIME (UTC)             ESTRADIOL (pg/mL)  TESTOSTERONE (pg/mL)
...
Measured labs in range
TIME (UTC)             ANALYTE      MEASURED (pg/mL)  PRIOR MODEL (pg/mL)
2026-01-14T08:00:00Z   testosterone 5500.00           4800.00
Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.

$ hrt calibrate --analyte testosterone --method exposure \
    --from 2026-01-01T00:00:00Z --to 2026-01-15T00:00:00Z --step 1d
Analyte: testosterone    Method: exposure
Assumptions: exposure factor s in [0.250, 4.000], prior log2 s ~ N(0, 0.75^2),
observation relative error 0.30
Estimate: s = 1.150 (90% interval 0.980 .. 1.310)
...
TIME (UTC)             PRIOR (pg/mL)  CALIBRATED (pg/mL)
...
Measured labs
TIME (UTC)             MEASURED (pg/mL)  PRIOR (pg/mL)  CALIBRATED (pg/mL)  STATUS
...
Data quality: 2 usable labs, 0 excluded, 0 after window.
Calibration only adjusts model predictions; recorded doses and lab values are unchanged.
Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.
```

Refusal shape:

```
Calibration refused: exposure-ke requires at least 4 usable labs; found 2.
...
Calibration refused: factor k is not identifiable; 90% interval width 1.25 exceeds 1.00 log2 limit.
```

## Tests and verification

Add unit, integration, and CLI tests alongside existing patterns; run
`tools/verify.sh` across debug, release, and ASan/UBSan.

- **Lab model/units**: exact conversions including T ng/dL -> pg/mL x10,
  T ng/mL, E2 pg/mL; expected rejections for excess fractional digits,
  unsupported unit/analyte, negative/out-of-range values, invalid time; zero
  storage allowed; canonical formatting.
- **Codec/schema**: schema 1 decode gives empty labs; schema 2 round-trip
  preserves labs; encode emits schema 2; strict keys/integers/analyte-unit-id
  validation/duplicate ids/unknown schema rejected; migration on save; labs
  survive sealed-mode open/save in at least one sealed mode; existing vault
  tests remain green.
- **Lab CLI**: add/list/remove happy paths and validation errors; ids
  allocated as max+1 with uniqueness enforced (matching dose id behavior);
  password-protected vault flow uses existing patterns; no dose changes.
- **Forecast overlay**: modeled labs in inclusive window appear at exact
  collection times sorted time then id with prior model computed at that time;
  non-modeled labs and out-of-window labs absent; no labs leaves output
  unchanged; disclaimer still present.
- **Calibration math**: fixed-point grid/weights/post-processing unit tests;
  tool handles 0/1 lab, missing dose context, zero measurement, capped/zero
  prediction, future labs excluded, invalid saturated grid candidates; method
  registry selection and no fallback; deterministic repeated result.
- **Synthetic recovery**:
  - `exposure`: generate labs from the real model with a grid-aligned true
    factor such as `t_s = -0.5` (`s ~ 0.707`) on a dose schedule with at least
    2 usable points; fit recovers within one grid step and the 90% interval
    contains the truth (allowing quantization tolerance).
  - `exposure-ke`: generate synthetic labs using modified `ke = k*ke` with
    grid-aligned factors such as `t_s = +0.25` and `t_k = -0.25` across
    multiple times spanning rise/elimination; fit recovers both factors within
    grid/rounding tolerance and intervals contain truth.
- **Bounds/refusal**: extreme ratios hit bounds without overflow, stay within
  bounds, and emit bound warning; 0/1 lab refusal for `exposure`; fewer than 4
  labs, fewer than 2 distinct times, and deliberately shape-uninformative data
  refusal for `exposure-ke`; direct unit test of the >50% width identifiability
  rule; refusal displays prior curve and measurements.
- **Safety/read-only**: output always contains exact disclaimer and no dose
  advice; vault file bytes unchanged by `hrt calibrate` for both accepted and
  refused paths (including sealed vault); stored doses and labs unchanged;
  calibration never writes a vault.
- **Determinism/no-float**: no floating-point types/operations in new domain
  code; repeated identical invocations produce identical results.

## Documentation updates

During implementation:

- Add `docs/pk/calibration.md` describing factors, bounds, priors, observation
  error, grid math, posterior weights/angles, refusal thresholds, data-quality
  behavior, and limitations; explicitly state these are conservative
  calibration algorithm settings informed by the variability documented in
  existing PK evidence files, not new clinical PK parameters.
- Update `docs/plan/data-and-crypto.md` for schema 2/labs/migration.
- Update `docs/plan/pk-model.md` with the chosen bounded methods and link to the
  calibration doc.
- Resolve OQ-09 in `docs/plan/open-questions.md`, recording that multiple
  selectable bounded methods ship and that broader multi-parameter fits still
  require their own design and evidence.
- Update `README.md` with lab and calibration commands, method descriptions,
  examples, schema migration note, and safety wording; update architecture
  layout references if needed.
- After design approval, write the execution plan at
  `docs/plan/plans/0.0.3.md` following the project plan format.

## Left to the implementation plan

- Exact header/file split and names within the proposed layout; exact renderer
  column widths and generic fixed-point decimal formatting helper placement.
- Exact wording of individual exclusion/refusal/data-quality reason strings
  (must be stable and testable) and detailed table headers.
- Specific dose schedules/timestamps and quantization tolerances for synthetic
  recovery tests and a concrete shape-uninformative dataset for the end-to-end
  identifiability refusal test (plus a direct unit test of the width rule).
- Whether all storage modes are covered by new integration tests or a
  representative sealed mode plus existing matrix reuse.
- Commit split and ordering of documentation/plan updates.
