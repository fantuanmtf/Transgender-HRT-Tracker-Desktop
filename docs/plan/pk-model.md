# Pharmacokinetic Model

This document defines how `hrt` models hormone concentrations and how evidence
enters the code. It does not contain final clinical parameter values; those
live in one evidence document per drug under `docs/pk/`. No parameter may be
copied from memory, a forum, or another app.

## Purpose and limits

The model estimates a concentration-time curve for the hormones a user
records, using published population pharmacokinetic data. It is an educational
and organisational aid. It is not a therapeutic drug monitoring service, not a
dose calculator, and not a diagnostic tool.

Consequences:

- A curve is always labelled as a model estimate and never as a measured
  level.
- An individual's measured level can differ substantially from a population
  prediction because of absorption, metabolism, injection technique, product
  strength, sampling timing, and many other factors.
- When a lab disagrees with the model, the app shows both and does not quietly
  bend the model toward the lab.
- The model does not infer a dose from a lab result. Calibration only adjusts
  bounded individual factors and never emits a dose recommendation.

## Model structure

### 0.0.1: one-compartment Bateman models

The first release models each dose as a first-order input into a
one-compartment body with first-order elimination. For a dose `D` (µg) given
at time `t_d`, with bioavailability `F`, volume of distribution `V` (L),
absorption rate `ka` (s⁻¹), elimination rate `ke` (s⁻¹), and optional lag
`t_lag` (s), the contribution at time `t` is:

```text
dt = t - t_d - t_lag
if dt <= 0 or D <= 0:  C = 0
if ka != ke:
  C = (F * D * 1000 / V) * (ka / (ka - ke)) * (exp(-ke * dt) - exp(-ka * dt))
if ka == ke:
  C = (F * D * 1000 / V) * (ka * dt) * exp(-ke * dt)
```

`C` is in pg/mL because `D` is in µg and `V` is in L: `1 µg/L = 1000 pg/mL`.
The total level is the saturating sum of the contributions of all matching
doses:

```text
C_total(t) = sat_sum over doses i of C_i(t)
```

Model notes:

- Oral estradiol: immediate first-order absorption with first-pass effect
  represented in `F`; the model predicts estradiol, not estrone.
- Sublingual estradiol: first-order input with parameters appropriate to the
  cited study. The 0.0.1 requirement fixes a 60-minute hold; the evidence
  document must state whether that is represented as an absorption duration,
  a lag, or a limitation of the source data, and must not silently claim the
  source studied a 60-minute hold if it did not.
- Testosterone cypionate intramuscular: first-order release from the depot
  into a one-compartment testosterone disposition model. The evidence document
  must state whether ester hydrolysis and injection-site absorption are
  collapsed into one apparent `ka`.
- All three use the same `bateman.h` kernel; differences live in the
  descriptor and evidence document, not in copy-pasted solver code.

Later versions may add two-compartment disposition, separate ester and
hormone compartments, transdermal lag/depot behaviour, and route-specific
absorption models. They must implement the same `app`-level contract: given
doses and a target time, return `PgMl` values with explicit cap flags.

### Analytes

`Analyte` is a small enum in `drugs/common/analyte.h`. 0.0.1 uses:

- `estradiol` — predicted by oral and sublingual estradiol descriptors.
- `testosterone` — predicted by testosterone cypionate IM.

A forecast row contains one level per analyte. If no active dose contributes
to an analyte, its estimate is `0.00 pg/mL`. Adding an analyte later requires
a new enum value, evidence docs, and output tests; it is not done by abusing
a string key.

### Units and precision

- Doses: integer µg; parsed from mg decimals without floating point.
- Time: integer seconds since the UTC epoch.
- Internal concentration: Q32.32 fixed-point pg/mL (`hrt::Fp`).
- Display: integer hundredths of pg/mL, always `xxx.xx pg/mL`.
- Parameters: stored as fixed-point constants in the drug header. The
  evidence document records the decimal value, unit, source, and the
  conversion (for example, half-life to `ke = ln(2) / (t_half * 3600)`).
  Conversion performs no floating-point arithmetic at runtime.

### Stability at extreme inputs

The model must be total over the input domain:

- Dose zero or before the dose contributes zero.
- Negative or malformed input is rejected at the boundary, not passed to the
  kernel.
- `ka <= 0`, `ke <= 0`, `F <= 0`, `V <= 0`, or non-finite-equivalent states
  are invalid descriptors; the kernel returns an error and descriptor tests
  fail at build/test time.
- `ka == ke` uses the limit formula, never divides by zero.
- Any fixed-point overflow saturates. `Fp` never wraps; `PgMl` sets its
  `capped` flag. Forecast rows carry the saturation information to the
  renderer.
- Large elapsed times where both exponentials underflow produce zero, not a
  negative value. The Bateman difference is evaluated so that rounding cannot
  make the level negative; a negative result is clamped to zero and recorded
  as a numeric clamp.
- The test suite sweeps doses from zero through very large values until numeric
  saturation, elapsed times from zero to decades, repeated doses, `ka == ke`,
  very large and very small rates, and asserts no crash, no wrap, no negative
  display, and a cap flag whenever fixed-point saturation occurred.

## Evidence protocol

Every model change follows this protocol before code is merged.

1. Search with the `pubmed-search` MCP tools (or an equivalent PubMed query
   if unavailable). Record the query, date, PMID, DOI, and study type.
2. Read the abstract and, where available, the full text or tables. Record
   study population (transgender women/men, cisgender, hypogonadal, etc.),
   sample size, drug product, route, dose, sampling schedule, assay, and the
   reported PK parameters. Check retraction/erratum status.
3. Prefer studies in transgender populations when they exist. If only
   cisgender or other populations are available, say so and state the
   extrapolation. Do not describe a cisgender male testosterone study as a
   transgender study.
4. Extract parameters that the model actually uses. If a source reports a
   half-life, clearance, volume, or AUC rather than `F`, `V`, `ka`, `ke`,
   show the conversion and uncertainty. Do not silently average incompatible
   products (for example, different gel concentrations or injection vehicles).
5. Write the evidence document first, following the template below. If the
   evidence is insufficient to support a model within its stated domain, do
   not invent parameters: report the gap and escalate before implementing that
   drug.
6. Add a golden or property test tied to the documented values where possible.
   The test file must name the evidence document it implements.

### Evidence document template

Create `docs/pk/<drug_id>.md` with these sections:

- **Identity** — generic name, ester/salt, strength conventions, routes and
  products covered.
- **Analyte and model** — which analyte is predicted, equations and
  compartment structure.
- **Parameters** — table: symbol, value, unit, derivation, source (PMID/DOI,
  table/figure), between-subject variability if reported.
- **Domain and bounds** — evidence dose range, note that there is no model
  input ceiling, sublingual hold or other route assumptions, population
  restrictions.
- **Assumptions and limitations** — what is collapsed, extrapolated, or
  unknown; product differences; interaction with other drugs.
- **Validation** — predicted vs. observed values or AUC/peak/trough from the
  source where available; what was checked in tests.
- **Covariates** — whether age, weight, height, or any other covariate is
  used; if not, say so explicitly.
- **References** — full citations plus PMID/DOI and access date.

`docs/pk/README.md` holds the shared method, the equation, unit derivation,
limitations, and links to each drug document.

## Drug coverage map for 0.0.9

The catalog is organised by regimen direction, then class, then one header per
drug/route. 0.0.5 implements the full inventory below: the three existing
forecast models (estradiol oral, estradiol sublingual, testosterone cypionate
IM) remain forecast-capable, and the other 25 entries are explicitly
tracked-only with per-drug evidence notes. Tracked-only entries record
canonical micrograms (or exact product-specific gel grams converted to
micrograms) and never produce a fabricated concentration or T-suppression
curve. Later PK/PD and latent-effect work follows the approved 2027-01-01
design; an entry still needs a defensible evidence-backed model before it can
become forecast-capable.

### Transfeminine (`drugs/transfem/`)

| Class | Entries to evaluate | Expected 0.0.9 capability |
|---|---|---|
| Anti-androgen | spironolactone, cyproterone acetate, bicalutamide, GnRH agonists (leuprorelin, goserelin, triptorelin) | Dose tracking and safety notes; forecast only where a defensible concentration model exists |
| Estrogen | estradiol oral, estradiol sublingual/buccal, transdermal gel, transdermal patch, estradiol valerate IM, estradiol cypionate IM, estradiol enanthate IM, estradiol undecylate IM | Forecast where evidence supports; estradiol hemihydrate handled as an equivalent where appropriate |
| Progestogen | micronized progesterone (oral; other routes only if evidence is adequate), optional dydrogesterone | Dose tracking first; forecast only with evidence |

Anti-androgen caution: spironolactone, bicalutamide, cyproterone acetate, and
GnRH agonists do not act through a single simple concentration compartment for
their anti-androgenic effect. The app must not fabricate a "testosterone
suppression curve" from a drug concentration. Their dose records, interactions
relevant to safety notes, and (where modelled) their own plasma concentrations
are separate concerns.

### Transmasculine (`drugs/transmasc/`)

| Class | Entries to evaluate | Expected 0.0.9 capability |
|---|---|---|
| Androgen | testosterone cypionate IM/SC, testosterone enanthate IM/SC, testosterone undecanoate IM, testosterone gel (1%, 1.62%, 2%), transdermal patch, pellets | Forecast where product-specific evidence supports; otherwise dose tracking |
| Adjunct | GnRH agonists, progestins for menses suppression, finasteride/dutasteride (tracked, with safety notes) | Dose tracking and safety notes; no invented hormone curve |

### Product-specific dosing units (especially gel)

- Doses are stored as micrograms of the hormone, not grams of gel. A gel
  product needs its concentration and measured unit to convert.
- The user recalled "one caliper = 25 g" and asked for the literature. The
  evidence points to a much smaller application, not 25 g:
  - Oestrogel 0.06% w/w estradiol gel contains 0.6 mg estradiol per gram.
    Archer et al. (PubMed PMID 14627859, DOI 10.1097/01.GME.0000070526.74726.8A)
    used 1.25 g gel (0.75 mg estradiol) daily, with 2.5 g (1.5 mg) if needed.
  - Brennan et al. (PMID 11294513, DOI 10.1097/00007691-200104000-00007)
    measured median steady-state estradiol after 0.625, 1.25, and 2.5 g gel
    (0.375, 0.75, 1.5 mg estradiol); concentrations were dose-proportional and
    stable across weeks 4–12 (for example 33.5 and 65.0 pg/mL at 1.25 and
    2.5 g in study 1).
  - Walters et al. (PMID 9651909, DOI 10.1016/S0378-5122(98)00009-7) describes
    2.5 g Oestrogel over 720 cm² as the recommended dose and notes 0.06% vs
    0.1% products differ. Taechakraichana et al. (PMID 10087717) used 2.5 g gel
    (1.5 mg estradiol) daily.
  - Therefore a typical measured application is likely 2.5 g gel = 1.5 mg
    estradiol (or 1.25 g = 0.75 mg), not 25 g and not 25 mg. A 25 g tube is
    package size. These are postmenopausal, mostly cisgender studies and are
    not transgender-specific evidence; a gel forecast still needs its own
    evidence document and product-specific conversion (0.0.5).
- Implementation must define product-specific application units in the
  evidence/descriptor for each gel, show the conversion to mg of estradiol,
  and test it. Do not encode a universal caliper conversion.
- 0.0.5 implementation: `hrt dose add` accepts `--gel-grams` only for gel
  entries (up to 3 decimals, exact whole-microgram conversion; no rounding) and
  rejects `--mg` for gels and `--gel-grams` for non-gels. Concentrations are
  0.06% = 600 µg/g, 1% = 10000 µg/g, 1.62% = 16200 µg/g, 2% = 20000 µg/g.
  For example 1.25 g of 0.06% gel = 750 µg = 0.75 mg, displayed as
  `0.75 mg (1.25 g gel)`. The 25 g tube is package size and is not a dose
  unit; there is no package-size CLI option. Gel entries are tracked-only in
  0.0.5 (no concentration curve).

## Numeric saturation and formatting

### No model dose ceiling

The user removed the earlier 100000 mg sublingual and 10000000 mg oral model
ceilings. There is no per-drug `max_dose_ug` and no clamp-before-evaluation.
The sublingual 60-minute hold requirement remains and must be documented in
the evidence file.

Stored doses are integer micrograms. A decimal input that exceeds the signed
64-bit microgram storage bound is rejected as an out-of-range input rather than
silently changed. Within the representable range the dose is stored unchanged
and evaluated as recorded.

### Runtime rules

For each dose event and matching descriptor during forecast:

1. Evaluate the stored dose directly with the Bateman kernel. Large values may
   saturate internally, but saturation is a numeric event, not a dose clamp.
2. Sum contributions using saturating `Fp`; if any addition, multiplication,
   exponential, or the final value saturates, mark numeric saturation.
3. Convert the result to `PgMl`. On saturation use the maximum sentinel
   (`2147483648.00 pg/mL`) and set `capped = true`.
4. The rendered value appends ` [capped]` whenever numeric saturation occurred.
   The stored dose event is never modified. The value auto-formats to the
   maximum sentinel rather than producing an error or an unformatted number.
5. Tests prove that increasing a dose far enough reaches the same saturated
   sentinel with `capped = true`, that saturation never wraps or becomes
   negative, and that non-saturating huge doses retain exact differences.

Invalid values (negative dose, non-numeric text, out-of-range timestamp, or a
dose above int64 microgram storage) are errors, not clamped values.

### Sublingual hold

The 0.0.1 sublingual estradiol model must record the 60-minute hold as a model
assumption. If source studies used a different hold or measured after
swallowing, the evidence document must state that difference; it must not
silently claim the study measured a 60-minute hold.

## Covariates: age, weight, height

The profile stores age in years, height in millimetres, and weight in grams.
They exist because the user asked for them and because future evidence-based
models may use them. The rule is:

- A covariate may affect a forecast only when the cited model explicitly
  includes it (for example, allometric scaling or a reported covariate
  effect). The evidence document must give the equation and source.
- If the evidence does not support a covariate, it is stored and displayed
  but has no effect on the curve. The docs and `drug show` output say so.
- No generic BMI adjustment, no guessed age decline, and no unsupported
  height/weight scaling. A placeholder adjustment is worse than none because
  it looks individualised when it is not.

For 0.0.1 the three initial descriptors are expected to use population
parameters only unless a source provides a covariate equation; the evidence
documents must state this explicitly.

## Labs and calibration (0.0.3)

0.0.3 implements bounded, deterministic calibration of at most two individual
factors against measured levels, with population parameters as the prior. The
full algorithm, priors, refusal rules, and limitations are documented in
[`../../pk/calibration.md`](../../pk/calibration.md).

- **Inputs:** lab analyte, exact canonical value in integer hundredths
  (`pg/mL` for estradiol/testosterone, `ng/mL` for progesterone/prolactin,
  `mIU/mL` for LH/FSH), unit, collection time, and the dose history around
  that time. Missing timing or dose context (or a zero/capped population
  prediction) prevents a point from being used and is shown as an exclusion
  reason.
- **Methods:** the user selects `exposure` (one bounded concentration
  multiplier `s`) or `exposure-ke` (`s` plus a multiplier `k` on the
  elimination rate constant `ke`). Both use base-2 log grids, hard bounds
  (`s in [0.25, 4]`, `k in [0.5, 2]`), Gaussian log2 priors, a 30% relative
  observation error, fixed-point posterior weights, and central 90% marginal
  intervals. There is no default method and no fallback.
- **Identifiability first:** `exposure` requires at least 2 usable labs;
  `exposure-ke` requires at least 4 usable labs across at least 2 distinct
  collection times. Calibration refuses if a 90% marginal interval exceeds
  50% of the allowed parameter range or if no valid grid candidate exists.
  Refusal shows the population model with the measurements overlaid; it never
  fits an unconstrained curve.
- **Output:** prior curve, calibrated curve, measured points at exact
  collection times, factor estimates and 90% marginal intervals (when
  accepted), bound warnings, and a data-quality statement with
  usable/excluded/ignored counts. Never a single "true level".
- **No feedback into dosing:** calibration is read-only and never suggests,
  changes, or ranks doses. It does not change stored doses or lab values.
  Every report ends with the model-estimate disclaimer.
- **Determinism:** fitting, weights, intervals, and rendering use integer
  fixed-point arithmetic only; no floating point. Grid factors use the
  existing fixed-point exponential on the log2 parameter grid.
- **Units:** estradiol and testosterone are stored in canonical `pg/mL`
  integer hundredths; testosterone `ng/dL` converts exactly as
  `pg/mL = ng/dL * 10`, and `ng/mL` as `pg/mL = ng/mL * 1000`, parsed exactly.
  Prolactin, progesterone, LH, and FSH are recordable in their own canonical
  units but are not fitted to the 0.0.1 E2/T models.

## Fixed-point PK/PD overlay (`hrt forecast --pd`)

The 2027-01-01 approved design adds an opt-in fixed-point physiology overlay
alongside the unchanged exogenous-only forecast. It is documented in
[`../../pk/pkpd.md`](../../pk/pkpd.md) and
[`../../pk/age_testosterone.md`](../../pk/age_testosterone.md):

- Endogenous total T baseline from Khairullah 2014 (PMID 25268961) pooled age
  midpoint means, with linear interpolation 6.5-18.5 years, clamp/extrapolation
  warning outside, optional profile override, and a 200.00 pg/mL adrenal floor
  after gonadectomy.
- HPG-axis suppression `R(t)` driven by effective E2, dynamic SHBG turnover
  driven by oral vs parenteral E2 induction and total T, and fixed-point
  free/bioavailable E2 (Södergård mass action) and T (Vermeulen quadratic).
- 30-day warm-up cap, hourly internal integration with exact step targets, and
  output rows sampled at exact requested times. No endogenous ovarian E2 is
  modeled; exogenous E2/T PK remains the fixed-point Bateman model.
- `hrt forecast --pd` keeps the standard table unchanged and adds the PD table
  plus warnings and the exact disclaimer. Antiandrogen concentration/effect
  curves are not fabricated; latent sensitivity/antiandrogen inference is
  handled only by the read-only calibration layer under the approved design.
- The overlay uses fixed-point arithmetic only. Later `include/hrt/infer/` is
  the sole numeric-exception layer for solving calibration equations, and
  displayed curves still use fixed-point predictors with bounded quantized
  factors.

## Documentation deliverables

- `docs/pk/README.md`: shared model, equations, evidence protocol, numeric
  saturation policy, limitations, offline runtime.
- `docs/pk/pkpd.md` and `docs/pk/age_testosterone.md`: fixed-point PK/PD overlay
  formulas, constants, warm-up, warnings, and age baseline evidence.
- `docs/pk/calibration.md`: bounded calibration methods, priors, refusal rules.
- `docs/pk/estradiol_oral.md`, `docs/pk/estradiol_sublingual.md`,
  `docs/pk/testosterone_cypionate_im.md`: 0.0.1 evidence gate.
- Later: one document per modelled drug/route, cross-linked from its header
  and from `hrt drug show`.
- Any change to equations, parameters, numeric bounds, or evidence must update
  the matching document in the same change.
