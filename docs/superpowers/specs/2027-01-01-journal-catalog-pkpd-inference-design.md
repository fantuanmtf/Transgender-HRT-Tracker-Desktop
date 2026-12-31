# Design: 0.0.4–0.0.5, PK/PD extensions, and advanced calibration

**Status:** Proposed for approval, 2027-01-01

## Intent and why

The project already records a private profile, doses, and exact-unit labs in a
local encrypted vault, and forecasts fixed-point estradiol (E2) and testosterone
(T) exposure with a small one-compartment Bateman model. The next request is
larger than two roadmap milestones:

- finish 0.0.4 (private journal) and 0.0.5 (broad, evidence-gated drug catalog);
- add the physiology the user asked for: age-specific population average total
  testosterone, gonadectomy status, free/bioavailable E2 and T, dynamic SHBG,
  and E2-mediated suppression of endogenous T;
- add a conservative, non-diagnostic way to represent individual differences
  such as apparently weaker E2 response and antiandrogen response;
- make blood-test import and fitting a first-class offline workflow, offering
  the existing fixed-point calibration methods plus the statistical methods
  discussed in Oyama's design: Hybrid-MIPD, EKF, OU-Kalman, and full Bayesian
  model averaging with Laplace evidence;
- keep the application **fully offline at runtime**. No network access, no
  telemetry, no downloads. Formulas, constants, evidence summaries, and code are
  embedded in the repository/binary. PubMed searches are development-time only.

The design also fixes a numeric boundary: **predicted curves remain
fixed-point**; floating point is permitted only inside the isolated inference
layer that optimizes statistical fits and computes uncertainty. The user
approved this split in principle.

## Goals

- A journal whose entries live inside the same encrypted vault as doses and
  labs, with add/list/show/edit/remove/search and UTF-8 round-trip.
- A catalog covering the roadmap's antiandrogen, estrogen, progestogen,
  androgen, and adjunct classes. Every catalog entry has an evidence document
  and is either forecast-capable or explicitly tracked-only. No fabricated
  curves.
- Product-specific gel dosing units (grams of gel converted exactly to
  micrograms of hormone) alongside the existing microgram storage.
- Vault schema evolution that is strict, testable, and migrates older schemas
  on save: schema 3 adds journal; schema 4 adds optional physiology profile
  fields and additional lab analytes.
- A fixed-point PK/PD prediction layer that adds:
  - age- and gonadectomy-dependent endogenous total T baseline (Khairullah 2014
    pooled age-band means, documented interpolation/clamping);
  - E2-mediated suppression of endogenous T via a bounded HPG indirect-response
    model;
  - free and bioavailable E2 (Södergård mass action) and free/bioavailable T
    (Vermeulen quadratic) using SHBG and albumin;
  - dynamic SHBG turnover with oral/parenteral E2 induction and T suppression;
  - opt-in `forecast --pd` output, keeping existing `forecast` output unchanged.
- A strict local CSV import for blood tests, all-or-nothing, with exact-unit
  validation and line-numbered errors.
- Advanced calibration methods selectable by the user alongside the existing
  `exposure` and `exposure-ke`:
  - `hybrid-mipd`
  - `ekf`
  - `ou-kalman`
  - `full-bayes`
- Every fit remains read-only with respect to stored doses and labs, shows the
  prior curve, calibrated curve, measurements, uncertainty, data-quality
  accounting, refusals, and the exact no-advice disclaimer.
- A conservative, non-diagnostic latent representation of individual E2
  sensitivity and antiandrogen response, only where data can support it, with
  explicit refusal and caveats. It must never be presented as a diagnosis or as
  a clinical "receptor test".
- Work delivered in three phases (A journal + catalog, B PK/PD, C import +
  inference) followed by one whole-branch code review and fix pass.

## Non-goals

- No network code, updater, telemetry, remote drug database, or runtime
  literature lookup.
- No clinical recommendations, dose changes, lab interpretation guide,
  reference ranges, diagnosis, or treatment advice. 0.0.6 owns guides.
- No deterministic concentration-to-T curve for antiandrogens where evidence
  does not support one; no fabricated antiandrogen plasma curves.
- No body-composition, lipid, hematocrit, amenorrhea, or VTE outcome models from
  Oyama #260 in this scope.
- No MCMC sampler (full Bayes uses deterministic MAP + Laplace evidence as in
  the reference); no per-patient random-effects Bayesian sampling.
- No persistent calibration state/method selection in the vault.
- No schema changes to the sealed envelope formats; they continue to carry the
  whole vault document unchanged.
- No fallback or silent default for `--method`; unknown/missing methods are
  usage errors listing all offered IDs.

## Constraints

- Header-only C++20 under `include/hrt/`; C11 crypto unchanged; no third-party
  runtime dependencies; CLI under `src/cli/`.
- `include/hrt/base`, `model`, `pk`, `drugs`, `pd` prediction code uses
  `Fp`/`i128` fixed point; no `float`/`double`. The only new floating-point code
  lives under `include/hrt/infer/` (documented isolation, tested by grep). The
  infer layer may mirror the documented equations to optimize, but every
  displayed curve is produced by the fixed-point predictor; tests compare the
  two on calibration fixtures.
- Vault JSON numbers are integers only. Strict codec rejects unknown/missing
  keys, non-integers, duplicate IDs, invalid analytes/units/values/timestamps,
  and newer schemas. Encode always writes the current schema.
- All vault writes go through atomic mode-0600 storage; sealed modes continue
  to encrypt the whole document; calibration and `forecast` never save.
- Every output that contains model levels ends with the exact line:
  `Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.`
- `calibrate` is read-only in accepted and refused cases; it never calls a save
  path.
- Offline: no networking APIs or new external runtime dependencies. Evidence
  and parameters are versioned in the repo and compiled/embedded locally.
- Evidence docs follow the existing `docs/pk/` protocol: identity, analyte/model,
  parameter table with derivation and source PMID/DOI, domain/bounds,
  assumptions/limitations, validation, covariates, references with access date
  and integrity status. PubMed records flagged corrected are not used as
  primary sources; where mentioned, the flag is noted.
- Existing tests stay green except explicit version/schema/output updates
  required by the new milestones. Existing `forecast` and `calibrate` outputs
  are unchanged when the new opt-in flags/fields are absent.

## Approaches considered

### 1. Scope and sequencing

- **One monolithic change:** implement everything before testing; rejects
  because schema, catalog, PD, and inference each have independent failure
  modes and would be unreviewable.
- **Three independent branches:** more overhead and conflicts over the vault
  codec and predictor.
- **Chosen: one branch, three phases with task-level plans** (A: 0.0.4 journal
  + 0.0.5 catalog; B: schema 4 + fixed-point PK/PD; C: import + floating-point
  inference + CLI), followed by one whole-branch review. Each phase leaves
  tests green and is independently useful. Design details for all phases are
  fixed here so later phases do not silently redefine earlier interfaces.

### 2. Numeric policy

- **Fixed point everywhere:** strongest consistency, but EKF/Laplace/optimizers
  and covariance/uncertainty math are impractical and brittle in Q32.32.
- **Floating point everywhere:** simpler math, but would violate the project's
  deterministic predicted-curve guarantee and the user's preference.
- **Chosen: fixed-point prediction; floating point isolated in
  `include/hrt/infer/`.** Prediction curves, saturation, formatting, vault
  storage, PD state integration, and forecast/overlay outputs stay fixed-point.
  The infer layer uses deterministic `double` algorithms and is the only place
  allowed to declare `float`/`double`. Calibration maps final factors back to
  fixed-point scales for prediction output. A repository scan test enforces the
  isolation.

### 3. Antiandrogen modeling

- **Deterministic concentration-to-T curve for every antiandrogen:** rejected;
  bicalutamide is a pure AR antagonist that can raise total T, spironolactone's
  active metabolites and variable T effect do not support the same curve, and
  GnRH depot pharmacology needs formulation-specific models. OQ-10 forbids
  fabricated T-suppression curves.
- **Ignore antiandrogens entirely:** fails the user's request to model their
  effect and to use recorded doses.
- **Chosen: evidence-gated catalog plus latent residual PD factor.**
  - 0.0.5 antiandrogen entries are tracked-only for concentration (no fake
    plasma or T curves); their doses, classes, safety notes, and evidence docs
    are recorded.
  - The population PD model predicts endogenous T from age/gonadectomy and
    E2-mediated HPG suppression only. It does not assign deterministic T
    suppression to antiandrogens.
  - With `calibrate --pd --method full-bayes`, a bounded latent antiandrogen
    endogenous-T factor `aa` may be fitted when antiandrogen doses are recorded
    at or before usable T labs and enough T labs exist. It is a transparent
    residual individual factor (step after first recorded antiandrogen dose),
    not a drug concentration or causal claim; its prior is neutral/wide, its
    interval is reported, and it is omitted with a note when no antiandrogen
    doses exist. If data cannot identify it, the fit refuses rather than
    inventing an effect.

### 4. E2 receptor sensitivity / individual differences

- **Call it a receptor test or diagnose "weak receptors":** rejected; no
  clinical evidence supports such a diagnosis in GAHT.
- **Ignore individual variation:** fails the user's request.
- **Chosen: conservative latent E2-sensitivity factor `rho` only in
  `full-bayes --pd`.** It scales E2 input to the HPG/SHBG PD equations, has a
  bounded prior centred at 1, is fitted only when the data and method rules
  allow, is reported as a model-based individual factor with uncertainty, and
  always carries the caveat that it is not diagnostic, not measured, and not a
  reason to change therapy. Other methods use `rho = 1` and say so.

### 5. Blood-test import format

- **Free-form CSV guessing columns/units:** rejected; unsafe.
- **JSON only:** awkward for spreadsheets/lab exports.
- **Chosen: strict local CSV** with exact header
  `analyte,value,unit,at`, quoted-field support, exact documented units, and
  all-or-nothing insertion. No delimiter guessing, no header aliases, no
  network. `lab add` remains for single entries.

### 6. Antiandrogen concentration forecasts (CPA/bicalutamide)

Deferred out of 0.0.5: the current forecast schema has E2/T analyzers and
fixed-point pg/mL columns; adding arbitrary drug analytes and units is a
separate feature with its own evidence work. Antiandrogen entries remain
tracked-only, but their doses are usable as PD context in Phase B/C. This is
the conservative reading of OQ-10.

## Detailed design

### A1. Journal (0.0.4)

**Vault/schema.** Bump schema to 3 after 0.0.4. Root keys are exactly
`schema, profile, doses, labs, journal`; `journal` is a required array (may be
empty). Schema 1 and 2 decode with an empty journal; encode always writes
schema 3. Journal entry object keys are exactly `id`, `at`, `text`:

- `id`: positive integer unique among current journal entries; allocation is
  max existing id + 1 with overflow check (same rule as doses/labs; no
  high-water counter; removing the highest id makes it available again).
- `at`: validated UTC instant; timestamp of the record.
- `text`: valid UTF-8, non-empty, no U+0000, at most 16384 bytes. Stored
  exactly, no normalization; JSON escaping round-trips all permitted Unicode
  and control characters. Line breaks are allowed in the stored text.

Strict codec: malformed shapes/missing or extra keys are corrupt data;
semantic errors keep their error codes; duplicate IDs invalid.

**CLI.** Add `hrt journal` with:
- `journal add --text <text> [--at <ISO-8601>]` (default now, UTC)
- `journal list` (ID, AT, preview of text with newlines escaped for the table)
- `journal show <id>` (prints exact text; no escaping of content except
  terminal-safe line output)
- `journal edit <id> --text <text>` (replaces text; keeps id/at)
- `journal remove <id>`
- `journal search <query>` (literal UTF-8 substring; case-insensitive for ASCII
  letters, exact bytes otherwise; prints matching rows like list)

Empty list prints exactly `No journal entries.`; add/edit/remove confirm with
`Added journal entry <id>.`, `Updated journal entry <id>.`, `Removed journal
entry <id>.`. All commands open the vault with the existing password flow and
save through the existing atomic path; no timestamps or text leak to logs.
Length/UTF-8/NUL errors are `invalid_argument`; missing entry is `not_found`.
Escaping in the list/table is display-only; stored text is never altered.

Tests: schema 1/2 migration; schema 3 round-trip; strict journal codec
(missing/extra keys, non-integer id, empty/oversized/invalid UTF-8/NUL text,
duplicate ids); CLI add/list/show/edit/remove/search with Unicode (Chinese,
emoji, combining marks, newlines), special characters, length boundaries;
sealed mode round-trip with journal text; search case behavior; no dose/lab
changes.

### A2. Broad catalog (0.0.5)

**Descriptor refactor.** `DrugSpec` becomes a definition with:
- id (stable lowercase snake_case), display name, direction/group, class name,
  route/formulation, and `model` optional:
  - forecast-capable: existing Bateman model parameters for an E2 or T analyte;
  - tracked-only: explicit reason and no model parameters.
- `dose_unit` support: `mg` for hormone mass; gel products use only
  `gel_grams` with exact percent concentration and `ug_per_gram` (exact
  integer derived from labeled percent: 0.06% = 600 µg/g; 1% = 10000 µg/g;
  1.62% = 16200 µg/g; 2% = 20000 µg/g). `dose add --gel-grams` accepts up to
  3 decimals, converts exactly to stored `dose_ug`, rejects any result that is
  not a whole microgram (no rounding), and prints the conversion (e.g. 1.25 g
  of 0.06% gel = 0.75 mg estradiol). Gel entries reject `--mg`; non-gel
  entries reject `--gel-grams`; supplying both is an error. There is no
  numeric per-dose ceiling and no special rejection of 25 g as a number: a
  25 g tube is a package size, not an application amount, so the CLI exposes
  no package-size option/unit and docs instruct entering the measured
  application in grams only (a user-entered 25 g application would be stored
  as 150 mg estradiol under the same no-ceiling rule).
- evidence doc path and short safety note shown by `drug show`.

Catalog entries (all classes from the roadmap; statuses fixed for 0.0.5):

| Class | IDs | 0.0.5 status |
|---|---|---|
| Estrogens | `estradiol_oral`, `estradiol_sublingual` | forecast-capable (existing) |
| | `estradiol_gel_006`, `estradiol_patch`, `estradiol_valerate_im`, `estradiol_cypionate_im`, `estradiol_enanthate_im`, `estradiol_undecylate_im` | tracked-only |
| Antiandrogens | `spironolactone_oral`, `cyproterone_acetate_oral`, `bicalutamide_oral`, `leuprolide_depot`, `goserelin_depot`, `triptorelin_depot` | tracked-only |
| Progestogens | `progesterone_oral`, `dydrogesterone_oral` | tracked-only |
| Androgens | `testosterone_cypionate_im` | forecast-capable (existing) |
| | `testosterone_cypionate_sc`, `testosterone_enanthate_im`, `testosterone_enanthate_sc`, `testosterone_undecanoate_im`, `testosterone_gel_1pct`, `testosterone_gel_1p62pct`, `testosterone_gel_2pct`, `testosterone_patch`, `testosterone_pellets` | tracked-only |
| Adjuncts | `finasteride_oral`, `dutasteride_oral` | tracked-only |

Each entry gets a `docs/pk/<id>.md` evidence document with identity, why it is
tracked-only or forecast-capable, exact dosing units/conversions, key evidence
citations (PMIDs from the development-time searches where applicable), safety
note, and limitations. Forecast-capable docs keep the full existing parameter
protocol.

**Dose and forecast behavior.**
- `dose add` accepts every catalog id; tracked-only doses are stored like any
  other dose (canonical µg). `--gel-grams` is accepted only for gel products
  and converted exactly; `--mg` remains for mass-based entries. Product-specific
  conversion is displayed in `drug show` and confirmations.
- `forecast` and `forecast --pd` skip tracked-only events when summing hormone
  concentration; they never error merely because a tracked-only drug is in the
  vault. If tracked-only doses fall in the forecast window, print one note
  after the table: `Tracked-only drugs not modeled in this forecast: <ids>.`
  Unknown drug ids and malformed doses still error exactly as before.
- `drugs` lists all entries with group/class and model status; `drug show`
  displays model status, route, units/conversion, evidence doc, and safety note.
- Catalog tests: unique ids, all roadmap coverage present, class/group/evidence
  links point to existing docs, forecast entries have valid fixed-point params,
  tracked-only entries have no params, gel conversions exact (1.25 g 0.06% =
  750 µg; 2.5 g = 1500 µg; non-whole-µg gel values rejected; `--mg` rejected
  for gels and `--gel-grams` rejected for non-gels; unknown package-size
  option rejected), saturation
  boundaries, per-forecast golden/property tests unchanged for existing drugs.
- Existing tests that used a synthetic non-forecast drug to get an error are
  updated to use an unknown id; a dedicated test covers skipping a catalog
  tracked-only drug with the note.

### B1. Schema 4: physiology profile and extra labs

Bump schema to 4 in Phase B. Root keys remain exactly
`schema, profile, doses, labs, journal`. Profile keys become exactly:
`direction, age_years, height_mm, weight_g, gonadectomy,
baseline_testosterone_pg_ml`.

- `gonadectomy`: one of `none`, `hysterectomy_only`, `gonadectomy` (complete
  gonadal removal; direction-neutral). Default in migrated profiles: `none`.
- `baseline_testosterone_pg_ml`: non-negative integer hundredths of pg/mL,
  `0` means unset. Positive values are validated with the same range as T labs.
  Default migrated value: `0`.
- Schema 1–3 decode fill the defaults; schema 4 requires both keys; encode
  always writes schema 4. Existing profile validation (age/height/weight)
  applies.

**Extra recordable analytes.** Extend `Analyte` with `shbg` (canonical nmol/L,
100 hundredths, 2 decimals) and `albumin` (canonical g/dL, 100 hundredths,
2 decimals). Aliases/conversions:
- SHBG: accept `nmol/L` only, integers or up to 2 decimals.
- Albumin: accept `g/dL` (≤2 decimals) and `g/L` (≤2 decimals, ×0.1 exact to
  g/dL hundredths; value stored as hundredths of g/dL; integer division exact
  with excess-nonzero rejection rules). No fitting of SHBG/albumin to E2/T
  curves; they are inputs/context.
- Schema-version analyte allowlist: schemas 1–3 accept only the six pre-existing
  analytes (estradiol, testosterone, prolactin, progesterone, lh, fsh); a
  schema 1–3 vault containing `shbg` or `albumin` is corrupt data. Schema 4
  accepts all eight. Encode always writes schema 4.

**CLI.** Add `hrt profile update`:
`--gonadectomy <none|hysterectomy_only|gonadectomy>` and/or
`--baseline-testosterone <value> --unit <pg/mL|ng/dL|ng/mL>` (unit required
with value; use the same exact T conversion as labs; stores canonical
hundredths; `--clear-baseline-testosterone` maybe not needed — restore by
setting? Simpler: accept `--baseline-testosterone 0 --unit pg/mL` to clear).
Requires at least one option; no unknown options; opens/saves vault; prints
`Updated profile.` plus the changed fields. `profile show` prints the new
fields when schema 4 (`Gonadectomy: ...`, `Baseline testosterone: <value> or
not set`). Existing `profile show` output for old vaults gains the defaults
after migration; tests update explicitly.

### B2. Fixed-point PK/PD prediction (`include/hrt/pd/`)

All population prediction equations remain fixed-point `Fp`; constants are
documented with sources and stored as fixed-point rationals. Prediction runs
only on recorded doses plus profile/labs context and never writes.

**Age/gonadectomy endogenous T baseline.**
- Use Khairullah 2014 PMID 25268961 pooled weighted mean total T at age-band
  midpoints: 6.5y 0.74, 8.5y 0.68, 10.5y 2.14, 12.5y 8.03, 14.5y 13.46,
  16.5y 16.93, 18.5y 16.70 nmol/L; convert ×28.84 to ng/dL (exact fixed
  constants in pg/mL hundredths: ×10 ng/dL→pg/mL).
- Interpolate linearly between midpoints for ages 6.5–18.5; clamp outside and
  mark an `age_extrapolated` flag (below 6.5 or above 18.5) shown in the PD
  output warnings. Adult >18.5 uses the 18.5 value as a documented
  extrapolation, not a new clinical claim.
- If `baseline_testosterone_pg_ml` is nonzero, use it as the population
  baseline and mark `baseline_source=profile`.
- Gonadectomy:
  - `none` and `hysterectomy_only`: endogenous T = baseline × HPG axis factor
    `R(t)`.
  - `gonadectomy`: endogenous T = 20 ng/dL = 200.00 pg/mL adrenal floor,
    independent of HPG factor; ovarian E2 contribution is not modeled in
    `--pd` (exogenous E2 only; document).

**E2-mediated HPG suppression** (Oyama #260/#208, constants cited in evidence
doc):
- `R(0)=1`, `kIn=kOut=1/24 h^-1`, `imax=0.95`, `IC50=50 pg/mL`.
- Effective E2 input `E = rho × predicted exogenous total E2` (population
  `rho=1`; latent `rho` only in full-bayes PD calibration).
- Target `target(t) = 1 − imax × E/(IC50+E)`.
- Step exact for constant E over dt: `R_next = target + (R − target)*exp(−kOut*dt)`.
- **Warm-up and integration grid:** define the state start
  `t0 = max(earliest recorded E2 dose at or before from, from − 30 days)` if an
  E2 dose exists at/before `from`; otherwise `t0 = from`. At `t0` set `R=1`
  (and `S=S0` below). Ignore dose history older than the 30-day warm-up cap for
  PD state initialization; document this assumption. Integrate from `t0` to
  `from` and across the forecast window on an internal grid of steps of
  `min(1 hour, remaining time)`, evaluating the fixed-point PK curves at each
  internal step. Output rows sample state at their exact times (no stepping
  only on `--step`; doses inside a large output interval are not skipped).
  For SHBG/HPG target over an internal step, use the concentrations at the
  start of that internal step (step-exact decay toward that target).

**Dynamic SHBG** (Oyama #203):
- Baseline `S0=40 nmol/L`; initialize `S=S0` at the same `t0` as HPG and
  integrate warm-up and forecast on the same internal grid.
- Turnover half-life 168 h, `k=ln2/168h`.
- Route classification for E2 induction: `oral` counts as oral;
  `sublingual`, `buccal`, and all injectable/transdermal routes count as
  parenteral (non-oral). `rho` multiplies the E2 input to both HPG and SHBG
  induction (effective E2 `rho × exogenous total E2`).
- E2 induction: oral route `Emax_o=3, EC50_o=75 pg/mL, hill=1`; parenteral route
  `Emax_p=2, EC50_p=500 pg/mL, hill=1`. The E2 model knows each dose's route;
  use the predicted concentration contribution mix `u_o=C_oral/EC50_o`,
  `u_p=C_parenteral/EC50_p`, `rise=(Emax_o*u_o+Emax_p*u_p)/(1+u_o+u_p)`.
- T suppression: `smax=0.4`, `SC50=600 ng/dL`, hill=1, `Tfactor=1 −
  smax × (T_total/SC50)/(1+T_total/SC50)` where T_total is total predicted
  (endogenous + exogenous) in ng/dL.
- Target `S_target = S0 × (1+rise) × Tfactor`. Integrate each internal step as
  `S_next = S_target + (S − S_target)*exp(−k*dt)`. For free-hormone display,
  use the latest SHBG lab at or before the current time if present, otherwise
  the dynamic predicted SHBG at that time; state this in the report/notes.
  Record dynamic SHBG as a model estimate, not measured truth.
- `aa` (only when full-bayes PD fits it) multiplies endogenous T (including the
  gonadectomy adrenal floor) from the first applicable antiandrogen dose onward;
  exogenous T is unchanged. That adjusted total T is what enters `Tfactor` and
  free/bioavailable T and the PD report.

**Free/bioavailable hormones** (Södergård/Vermeulen, Oyama #260/#203):
- E2 mass action with `K_SHBG=3.14e8 L/mol`, `K_alb=4.21e4 L/mol`, one site per
  SHBG, albumin default 43 g/L (use latest albumin lab ≤ time if present, else
  43 g/L), molar mass E2 272.38 g/mol, albumin 66500 g/mol. Solve the monotone
  free-E2 equation by fixed-point Newton/bisection to bounded tolerance; report
  free E2 and bioavailable E2 = free × (1 + K_alb×[Alb]).
- T Vermeulen quadratic: T nmol/L = total T ng/dL / 28.84; SHBG nmol/L;
  albumin sites `= (g/dL × 10 × 1e9)/66500` nmol/L; `K_SHBG=1.0 L/nmol`,
  `K_alb=3.6e-5 L/nmol`; `albFactor=K_alb×albSites`;
  `a=K_SHBG×(1+albFactor)`;
  `b=1+K_SHBG×SHBG+albFactor−K_SHBG×T`;
  `freeT=(-b+sqrt(b²+4aT))/(2a)`; bioavailable T = freeT×(1+albFactor); convert
  nmol/L back to pg/mL (×28.84×10). Fixed-point sqrt via integer Newton; no
  float.
- Total T = exogenous predicted T + endogenous predicted T; total E2 =
  exogenous predicted E2 (document no endogenous ovarian E2 in `--pd`).

**Forecast CLI.** Add opt-in `hrt forecast --pd` (all existing flags/validation
unchanged). Without `--pd`, output stays byte-identical to 0.0.3 modulo version.
With `--pd`, keep the standard E2/T table unchanged and after it print a
second table:

`TIME (UTC) | SHBG (nmol/L) | E2 FREE (pg/mL) | E2 BIO (pg/mL) | T TOTAL (pg/mL) | T FREE (pg/mL) | T BIO (pg/mL)`

plus warnings (`age baseline extrapolated`, population rho=1, antiandrogen
effects not predicted; use calibrate --pd) and the exact disclaimer last. The
standard forecast table remains population E2/T exogenous as before (no
endogenous T) so existing behavior is untouched. `forecast --pd` with tracked-
only doses also prints the tracked-only note. Overlay labs still works as
before; PD table does not alter lab overlay.

Tests: Khairullah lookup at band midpoints/clamps/profile override/gonadectomy
floor; HPG step and warm-up; SHBG dynamic values and route mix; free E2/T fixed
point vs analytic test values and error bounds; saturation/overflow never
wraps; `forecast --pd` output/warnings/disclaimer; default forecast unchanged;
schema 4 migration/strict codec/CLI profile update; lab SHBG/albumin units.

### C1. Blood-test CSV import

`hrt lab import <file>` reads a local UTF-8 CSV file:
- Exact header line `analyte,value,unit,at` (case-sensitive, no aliases).
- Comma delimiter; optional RFC-4180 double-quoted fields with doubled quotes;
  CRLF/LF; blank lines ignored; no comment lines.
- 1–10000 data rows; each row validated with the same analyte/value/unit/time
  rules as `lab add` (T `ng/dL` exact ×10, etc.). Extra/missing columns, bad
  quoting, invalid UTF-8/BOM, or any invalid row rejects the whole import with
  an error naming the line number; no partial insert and no save on failure.
- On success allocate ids in file order, append all labs, save once atomically,
  print `Imported <N> lab(s).`. Existing labs/doses/journal untouched.
- Read-only vault? Import saves; password/duress flows unchanged; sealed modes
  work because labs are inside the vault document.
- No network or external service.

Tests: valid mixed analytes/units, quoted fields with exact values (no numeric
rounding; excess non-zero fractional digits rejected), CRLF, blank lines,
all-or-nothing error with untouched vault bytes (plaintext + sealed), line
numbers for errors, row limit, duplicate rows allowed, id allocation order,
no timeout/network.

### C2. Advanced inference layer and calibration methods

**Isolation and displayed curves.** New files under `include/hrt/infer/` are the
only place using `double` (no `float`). They implement deterministic algorithms
over the same documented prediction equations; final scalar factors are
validated/bounded and applied through the fixed-point predictor for displayed
curves. Time-varying corrections (OU-Kalman, full-bayes drift) are also
rendered without floating-point model levels: the fixed-point base prediction
at each row is multiplied (saturating fixed-point multiply) by a per-row
fixed-point correction factor computed by the app layer from an infer-layer log
correction quantized to `Fp`. No `double` value is printed directly as a model
level. Curve bands are not rendered as extra table columns; 90% intervals are
reported in the fit summary (factor intervals and a named reference-time
correction interval). Tests compare infer-layer predictions to fixed-point
predictions within tolerance.

**Common predictions.** Calibration can run against:
- `standard` model (default, existing exogenous E2/T Bateman predictions);
- `pd` model when `--pd` is passed (E2 plasma from exogenous model; T total =
  exogenous + HPG/gonadectomy endogenous; full-bayes may add latent `rho`,
  `aa`). PD prediction fields are computed deterministically from recorded
  doses/profile.

**Method registry.** Existing `exposure`/`exposure-ke` stay exactly as 0.0.3
(fixed-point grid, constants, outputs). Add four method IDs:
`hybrid-mipd`, `ekf`, `ou-kalman`, `full-bayes`. Registry metadata includes
display name, description, required minimum data, factor metadata, model
support, evaluator. CLI `calibrate` requires explicit `--method`; missing or
unknown method is a usage error listing all six IDs and a one-line difference
each. No default/fallback. `--pd` is optional for the four new methods and is
rejected with usage error `--pd is not supported by method <id>` for
`exposure`/`exposure-ke`. Output names the model (`standard` or `pd`). Method
and model choice are not persisted.

**Shared definitions and assumptions** (algorithm settings informed by Oyama
reference and existing variability evidence; documented as conservative
software assumptions, not new clinical PK constants):
- Observation log SD `sigma_meas=0.13` (relative ~13%) unless a method below
  defines per-lab SD.
- Factors and bounds: `s` (exposure/amplitude) in `[0.25,4]`, log-range
  `ln(4/0.25)=2.7726`; `k` (clearance multiplier) in `[0.5,2]`, log-range
  `1.3863`; `rho` (E2 sensitivity) in `[0.25,4]`, log-range `2.7726`; `aa`
  (residual antiandrogen endogenous-T factor) in `[0.05,1]`, log-range
  `1.4979`. Priors are truncated to bounds: default `ln s ~ N(0,0.5²)`,
  `ln k ~ N(0,0.35²)`, `ln rho ~ N(0,0.5²)`, `ln aa ~ N(0,1.0²)`
  (`full-bayes` uses the Student-t prior for `ln s` stated below).
- Clearance field (used by `hybrid-mipd`, `ekf`, `full-bayes`): 21 log-spaced
  knots on `[0.5,2]`; at each knot scale all clearing rates of the selected
  analyte's **exogenous** PK model by that knot `k` (in `--pd` T, endogenous T
  is not scaled by `k`; E2 clearance changes may still change HPG output).
  Log-concentration is interpolated linearly across knots and clamped outside
  to endpoint; baseline is `k=1`. `s` is a log-amplitude offset:
  `P(t;s,k)=exp(ln s + G(t;k))` where `G(t;k)` is the log-concentration field
  including the selected model's PD background. For each lab time the field is
  evaluated by the canonical prediction equations; the infer layer mirrors the
  same equations in double for optimization.
- Distinct collection clusters: sort usable lab times ascending; the first lab
  starts a cluster; start a new cluster whenever the gap from the immediately
  preceding lab time is `>6 h`. Identical-time labs share a cluster. Cluster
  count is the number of such groups. Minimum-data rules count **usable** labs
  and these clusters. Same-time labs are processed in ascending id order.
- Usability is evaluated on the selected model's prediction: analyte matches,
  `at<=to`, measured>0, prior prediction at collection time is at least 0.01
  pg/mL (positive hundredths) and not capped. Under `--pd` testosterone the
  prediction includes the endogenous baseline/HPG floor, so pre-exogenous-dose
  labs can be usable (intended for baseline T fitting). Zero labs, capped
  predictions, and zero/sub-threshold predictions are excluded with reasons;
  excluded labs remain displayed. Labs after `--to` count as ignored. Future
  labs never enter fits.
- Refusal: if any fitted factor's 90% interval width in log space exceeds 50%
  of its allowed log range (`>1.3863` for s/rho, `>0.6931` for k, `>1.4979`
  for aa), or no valid candidate/evaluation exists, refuse. `ou-kalman` has no
  scalar factor-width rule (minimum-lab rule only). Bound-touch warning:
  continuous methods warn when the estimate or either 90% interval endpoint is
  within `0.001` log units of a bound; fixed-grid methods retain one-grid-step
  tolerance. A bound warning keeps the fit.
- All reports keep the existing output contract, add method/model lines, factor
  estimates and 90% intervals, assumptions/caveats, data quality, exact
  disclaimer last, read-only bytes unchanged, exit 0 on valid refusal. Only the
  point calibrated curve is tabulated; intervals/caveats are in the fit summary.

**`hybrid-mipd`** (requires ≥3 usable labs and ≥3 clusters):
- MAP over `(ln s, ln k)` including prior penalties; prior Gaussian for both as
  above.
- Likelihood always Student-t ν=4 (minimum is 3 usable labs; no Gaussian
  branch), per-lab log residual scale `sigma_meas=0.13`; objective is negative
  log posterior (`priors + Student-t terms`).
- Multi-start over 5 clearance knots; IRLS/damped Gauss-Newton with line
  search; convergence tolerance 1e-7, max 50 iterations; deterministic; if no
  finite MAP exists refuse (no valid candidate).
- 90% intervals from Laplace covariance at MAP (`H^{-1}` where `H` is the
  Hessian of `J=-log posterior` at MAP), clipped to bounds; report bound
  warning. Point calibrated curve uses MAP `s,k` through the fixed-point
  predictor.

**`ekf`** (requires ≥3 usable labs and ≥3 clusters):
- State `[a=ln s, k=ln k]`; initial mean 0, covariance diag `[0.5², 0.35²]`.
- Process noise `q00=ln(1.01)²`, `q11=ln(1.005)²` is added once per lab update
  regardless of elapsed time (same-time labs are updated sequentially in id
  order); measurement variance `0.13²`; observation model
  `ln(obs) = a + G(t;k)` with `G(t;k)` the log-concentration field; slope
  `∂G/∂ln k` by central finite difference with step `h=1e-4` in `ln k` inside
  bounds (one-sided at a bound). Clamp `a` to `[ln0.25,ln4]` and `k` to
  `[ln0.5,ln2]`.
- Final filtered state gives factor estimates (`s=exp(a), k=exp(k)`); 90%
  factor intervals from final covariance diagonal (`theta ± Z90*sqrt(diag)`
  in log, clipped to bounds). Point calibrated curve uses these final factors
  through the fixed-point predictor. No curve bands; output note "filtered,
  causal state".

**`ou-kalman`** (requires ≥2 usable labs; any clusters):
- Baseline prediction (`s=1,k=1,rho=aa=1`; no clearance/PD latent fitting).
- Log residual `m_i=ln(obs_i/pred_i)`; zero-mean OU with stationary variance
  `0.5²=0.25`, correlation time `tau=336 h`, measurement variance `0.13²`.
  Use the exact retrospective Gaussian-process/OU posterior (equivalent to
  forward Kalman + RTS smoother): `C_ij=0.25*exp(-|t_i-t_j|/tau)`,
  `A=C+0.13² I`. At lab times posterior mean `z=C A^{-1} m`, covariance
  `C-C A^{-1} C`. At any output time `t`, `c_i(t)=0.25*exp(-|t-t_i|/tau)`,
  `mu(t)=c(t)^T A^{-1} m`, `var(t)=0.25-c(t)^T A^{-1} c(t)`; correction factor
  `clamp(exp(mu(t)),0.01,100)` (also clamped for interval endpoints). This is
  continuous everywhere; it decays toward 1 outside the lab span and has no
  "factor 1 before first lab" discontinuity.
- Point calibrated curve: fixed-point base prediction × per-row quantized
  correction factor. Report one line at the latest usable-lab time: factor
  `clamp(exp(mu(t_last)),0.01,100)` and 90% interval
  `clamp(exp(mu(t_last) ± Z90*sqrt(var(t_last))),0.01,100)`, plus note
  "retrospective OU correction; time-varying, not a constant factor". No curve
  bands; no bound warning rule.

**`full-bayes`** (minimums: ≥3 usable labs and ≥3 clusters for standard and
`--pd` E2; for `--pd` T ≥4 usable labs and ≥3 clusters; PD requirements are
cumulative):
- Model for lab `i`: `y_i(theta)=ln(obs_i)-ln P_base(t_i;theta)` where
  `ln P_base(t_i;theta)=ln P0_PD(t_i;rho,aa)+ln s+[G(t_i;k)-G(t_i;0)]`; P0_PD
  is the fixed-point PD base prediction (exogenous E2/T plus endogenous T
  baseline/HPG/gonadectomy; `rho`/`aa` included only as described below), and
  `G` is the clearance field.
- Drift hypotheses: H0 (no drift) prior 1/3; six drift hypotheses
  `H(tau, share)` with `tau ∈ {336 h, 90 d=2160 h, 365 d=8760 h}` and
  `share ∈ {0.25,0.5}`, each prior 1/9 (total 2/3). Drift `d(t)` is zero-mean
  OU with covariance `C_d(t_i,t_j)=share*0.25*exp(-|t_i-t_j|/tau)` (stationary
  variance `share*0.5²`, using `0.5²=0.25`; literal variance units in `ln`).
  Drift is marginalized analytically, not carried as extra MAP parameters.
- Lab log SD `sigma_i = sqrt(0.13² + (5 pg/mL / obs_i)² + (1 h × local log
  slope_i)²)` capped at 2; local log slope is the central difference of
  `ln P_base` at `t_i ± 0.25 h`. Likelihood is **always Gaussian in log space**
  after drift marginalization: `C_h = C_d + diag(sigma_i²)`,
  `logL_h(theta) = -0.5*(y^T C_h^{-1} y + ln det(2π C_h))`. (No Student-t
  likelihood branch; robustness comes from the Student-t prior on `ln s`, the
  assay-floor term, bounds, and refusals.)
- Priors: `ln s` Student-t ν=4 scale 0.5 truncated to `[ln0.25,ln4]`; `ln k ~
  N(0,0.35²)` truncated to `[ln0.5,ln2]`; `ln rho ~ N(0,0.5²)` truncated to
  `[ln0.25,ln4]`; `ln aa ~ N(0,1.0²)` truncated to `[ln0.05,0]`. Use
  unnormalized prior densities (the same prior normalization cancels across
  hypotheses because all hypotheses share the same parameter dimension).
- Objective `J_h(theta) = -log prior(theta) - logL_h(theta)`. MAP by
  deterministic optimizer (starts: prior mean and clearance field knot
  centers/grid points; Gauss-Newton or coordinate search with convergence
  1e-7, max 100 iterations). Hessian `H_h` of `J_h` at MAP by central finite
  differences with fixed step `1e-4` log units (one-sided at a bound). If
  `det H_h <= 0` or any value is non-finite, hypothesis is invalid
  (`logZ=-inf`). Otherwise Laplace covariance `H_h^{-1}` and evidence
  `logZ_h = -J_h(MAP) + (d/2)*ln(2π) - 0.5*ln det H_h` (`d` = parameter
  dimension). If all hypotheses invalid, refuse with reason.
- BMA weights `w_h ∝ prior_h * exp(logZ_h - max logZ)` normalized; report each
  hypothesis weight. Factor `f` estimate = posterior weighted mean of MAP
  `ln f`; 90% interval = equal-tail 5%/95% quantiles of the Gaussian mixture
  `Σ_h w_h N(θ_h,f, (H_h^{-1})_{ff})`, computed by deterministic bisection on
  the mixture CDF then exponentiated and clipped to bounds; caveat "Laplace
  approximation, model-based uncertainty".
- Drift correction: at output time `t` for hypothesis `h`,
  `c_h,i(t)=share_h*0.25*exp(-|t-t_i|/tau_h)`,
  `mu_h(t)=c_h(t)^T C_h^{-1} y`, `var_h(t)=share_h*0.25 - c_h(t)^T C_h^{-1}
  c_h(t)` (H0 gives 0,0). Mixture mean log correction
  `mu_mix(t)=Σ_h w_h mu_h(t)`. Point calibrated curve = fixed-point base
  prediction with factor estimates from the weighted log estimates and
  per-row fixed-point multiplier `clamp(exp(mu_mix(t)),0.01,100)`. At the
  latest usable-lab time report 90% interval as equal-tail 5%/95% quantiles of
  the Gaussian mixture `Σ_h w_h N(mu_h(t), var_h(t))` (H0 contributes
  `N(0,0)`), computed by bisection, exponentiated and clamped. State "drift
  interval excludes parameter uncertainty"; factor intervals cover parameter
  uncertainty separately. No MCMC.
- Latent PD factors (`only full-bayes --pd`):
  - `--pd` E2: total E2 is unchanged by PD; `rho`/`aa` are not fitted and not
    reported; minima are standard (≥3 labs/≥3 clusters); output notes PD
    latent factors do not affect E2 and are not applicable.
  - `--pd` T: require ≥4 usable labs and ≥3 clusters, else refuse with
    `full-bayes --pd testosterone requires at least 4 usable labs and 3
    clusters; found <M> labs and <C> clusters`. `rho` is always included
    (affects HPG and SHBG induction); `aa` is included iff (a) at least one
    antiandrogen-catalog dose exists at/before the latest usable lab and (b)
    at least 2 usable labs occur at/after the earliest such antiandrogen dose.
    If (a) holds but (b) fails, omit `aa` (fixed 1) with note
    `insufficient usable T labs after antiandrogen exposure to fit aa`; if (a)
    fails, omit `aa` with note `no antiandrogen exposure before usable labs`.
    When included, `aa` is a step multiplier on endogenous T (including the
    gonadectomy floor) from the earliest recorded antiandrogen dose at/before
    the latest usable lab onward; exogenous T is unchanged; its adjusted total
    T enters SHBG `Tfactor` and free T. Both `rho` and `aa` are subject to the
    interval-width refusal rule. Caveats: `rho` is not a diagnosis/receptor
    test; `aa` is a residual non-causal individual factor, not drug
    concentration or proof of drug effect.
- Report includes posterior weights per drift hypothesis, factor estimates and
  90% marginal intervals, reference-time correction interval, caveats, data
  quality, exact disclaimer.

**CLI calibration flow.**
- `hrt calibrate --analyte <estradiol|testosterone> --method <id> --from ...
  --to ... --step ... [--pd]`. New methods accept optional `--pd`; fixed
  methods reject it with the usage error above. Missing/unknown method error
  lists all six IDs and one-line differences.
- Minimums at a glance: exposure ≥2 usable labs (existing); exposure-ke ≥4
  usable labs and ≥2 distinct times (existing); hybrid-mipd ≥3 labs and ≥3
  clusters; ekf ≥3 labs and ≥3 clusters; ou-kalman ≥2 labs; full-bayes ≥3
  labs and ≥3 clusters (PD T: ≥4 labs and ≥3 clusters plus `rho`/`aa` rules
  above). Valid refusal exits 0 and prints prior curve/measurements/reason.
- Reports include method ID/name, model, assumptions (priors/bounds/drift/
  observation settings), accepted estimates/refusal reason, prior and
  calibrated tables (calibrated column omitted on refusal), measured-lab
  statuses, data quality, model-based uncertainty caveat, read-only statement,
  exact disclaimer last. Valid refusal exits 0; invalid inputs/usage/errors use
  existing exit codes.
- `full-bayes --pd` report includes latent `rho` and `aa` estimates when
  enabled with non-diagnostic/non-causal caveats; when `aa` is omitted the note
  says why; when data are below minimum the fit refuses naming the minimum.
  No diagnosis, no dose advice.

Tests:
- Isolation grep: no float/double outside `include/hrt/infer/` in new domain
  code; infer tests compare predictions to fixed-point predictors within
  tolerance; no network calls; displayed calibrated values equal fixed-point
  base × quantized correction.
- Each method unit tests: deterministic repeat, prior/refusal thresholds,
  synthetic recovery (standard E2 exposure s≠1, T exposure with k≠1), interval
  coverage/width behavior, saturation/zero exclusions, bound warnings,
  identifiability refusal (<3 labs/clusters, insufficient PD data), ignored
  future labs, invalid method/analyte/option errors; dead Gaussian branches
  absent; OU no discontinuity before first lab and variance formula; full-bayes
  Gaussian drift-marginalized likelihood, Laplace convention `H^{-1}` /
  `logZ`, mixture quantiles, weights; PD latent inclusion/omission/refusal
  cases and non-diagnostic wording.
- PD tests: age baseline interpolation/clamps/profile override/gonadectomy;
  HPG suppression including E2 suppression and warm-up; internal 1h grid and
  SHBG route mix; free/bioavailable E2/T; `rho` affects HPG and SHBG;
  gonadectomy floor multiplied by `aa`; `rho`/`aa` only in full-bayes --pd T;
  non-diagnostic wording.
- CLI tests: import all-or-nothing/line errors/plaintext+sealed; new methods
  accepted/refused read-only bytes unchanged (plaintext+sealed), explicit
  method no default, `--pd` rejection for fixed methods, exit codes,
  disclaimer last, no advice wording, repeated output deterministic; existing
  calibration methods unchanged.
- Docs: `docs/pk/calibration.md` extended with new methods/constants and PD
  caveats; new `docs/pk/pkpd.md` (formulas/sources), `docs/pk/age_testosterone.md`
  (Khairullah table + interpolation/clamps + citation), per-drug evidence docs,
  README schema migration/commands/offline/safety, plan docs updated
  (open-questions OQ-10 resolved with tracked-only + latent PD decision), plan
  README status.

## Evidence and offline plan

- All runtime evidence/parameters live in repository headers and docs; no HTTP
  client, socket, DNS, telemetry, or updater code. Tests include a source scan
  for network APIs/headers and assert all referenced evidence docs exist
  locally.
- PubMed development-time evidence already gathered in `/tmp/opencode/pubmed/`
  and summarized in project docs. New catalog docs cite the relevant PMIDs
  (e.g. Misakian 2025 40639470; bicalutamide 15509184/39691186/41625007; CPA
  9349934/34274044; spironolactone 34274044; GnRH 20435244/22691297/28028737;
  E2 routes 34781041/29756046/38029927; gonadectomy 36201493; SHBG 36205798/
  28673039; free T 40929374; Khairullah 25268961). Flagged corrected records
  (39288020, 25240469, 41633803) are not used as primary sources; if cited,
  their correction status is explicit.
- Every evidence doc records access date and integrity status as required.

## Safety and privacy

- Journal/labs/profile/PD context remain inside the same encrypted vault and
  sealed envelope; no plaintext logging; no telemetry/network.
- No diagnosis of receptor sensitivity or antiandrogen response; latent factors
  are model-fitting summaries with wide caveats, never clinical tests.
- Saturation/overflow never wraps; labs with capped predictions excluded;
  calibration refusals stay in bounds; huge doses/values tested.
- No advice language or dose changes; calibrate and forecast (including --pd)
  stay read-only w.r.t. stored doses/labs/journal; exact disclaimer last.
- Tracked-only drugs never create fake hormone curves; forecast notes them.
- Spec is a vision document; unexpected inputs (empty/oversized journal, bad
  CSV, missing profile fields, tracked-only doses, extreme labs) must fail
  visibly and safely rather than silently producing numbers.

## Verification and rollout

- TDD per task; full debug ctest after each task; `bash tools/verify.sh`
  (linux-debug, linux-release, linux-asan-ubsan) at phase boundaries and before
  review; grep checks for float isolation and network APIs; documentation and
  version tests.
- Version bumps: 0.0.4 after journal, 0.0.5 after catalog, then 0.1.0 after PD
  + inference (update CMake/version header/tests and docs). Historical plan
  files are not rewritten.
- After all phases: fresh whole-branch review with the code-reviewer prompt;
  fix Critical/Important findings with TDD; record rulings and deferred minors;
  then present integration options.

## What is left to the builder

- Write task-level plans for each phase (schema/journal CLI, catalog/evidence,
  schema 4/PD predictor, CSV import, infer layer, calibration CLI/report,
  docs, verification), with exact file paths, interfaces, fixed constants,
  test names/assertions, and commit steps.
- Confirm all cited evidence numbers from saved development-time sources before
  writing evidence docs; do not invent missing parameters. If a catalog entry
  cannot meet the evidence gate, keep it tracked-only with its reason.
