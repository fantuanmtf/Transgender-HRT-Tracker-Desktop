# PK Evidence and Shared Method (0.0.1)

This directory holds the evidence documents from which `hrt` 0.0.1 copies
pharmacokinetic constants. The model is an educational estimate, not a lab
result and not medical advice. Nothing here recommends a dose or a dose change.

See [`../plan/pk-model.md`](../plan/pk-model.md) for the governing policy and
[`../plan/architecture.md`](../plan/architecture.md) for the numeric types.

## Equation used by all three 0.0.1 models

Each dose is a first-order input into one compartment with first-order
elimination. For a dose `D` (µg) at time `t_d`, bioavailability `F`, volume
`V` (L), absorption rate `ka` (s⁻¹), elimination rate `ke` (s⁻¹), and lag
`t_lag` (s):

```text
dt = t - t_d - t_lag
if dt <= 0 or D <= 0:  C = 0
if ka != ke:
  C = (F * D * 1000 / V) * (ka / (ka - ke)) * (exp(-ke * dt) - exp(-ka * dt))
if ka == ke:
  C = (F * D * 1000 / V) * (ka * dt) * exp(-ke * dt)
```

`C` is in `pg/mL`. Contributions from all doses of the same analyte are added
with saturating fixed-point arithmetic. Parameters are constants in the drug
headers; runtime code never uses floating point.

## Units and conversions

- `D` is micrograms, `V` is litres, `F` is dimensionless.
- `F * D / V` is `µg/L`; multiply by `1000` to get `pg/mL`. Thus
  `1 µg/L = 1000 pg/mL` and `1 mg = 1000 µg`.
- `t` is seconds. A rate reported per hour is divided by `3600`; a rate per
  day is divided by `86400`.
- Exposure in the source papers is usually `pg·h/mL`. For this model:

```text
AUC0-inf (pg·h/mL) = F * D_ug * 1000 / (V_L * ke_per_hour)
```

- When a study reports a terminal half-life, `ke = ln(2) / t_half` in matching
  time units. This is an effective rate for a one-compartment approximation,
  not a claim that the real concentration-time curve has one exponential.

## Parameter derivations

The evidence files show every numerical step. The shared algebraic steps are:

1. **Elimination rate.** From a terminal half-life:
   `ke_per_hour = ln(2) / t_half_hours`.
2. **Absorption rate.** For a one-compartment model with no lag, the peak time
   for `ka != ke` is:

   ```text
   Tmax = ln(ka / ke) / (ka - ke)
   ```

   Given `Tmax` and `ke`, solve for the larger root `ka > ke` within
   `ke < 1 / Tmax`. Do not use a root with `ka = ke` unless the data actually
   specify that limit; the equal-rate formula is the limit, not a shortcut for
   a general fit.
3. **Volume.** With `D` in µg and `Cmax` in pg/mL, evaluate

   ```text
   factor = (ka / (ka - ke)) * (exp(-ke * Tmax) - exp(-ka * Tmax))
   Cmax = (F * D * 1000 / V) * factor
   ```

   and solve for `V` (or apparent `V/F` when `F` is fixed by convention).
4. **Effective fits.** A one-compartment curve cannot reproduce both the rapid
   early distribution and the long terminal phase caused by enterohepatic
   recycling or multi-compartment disposition. For oral and sublingual
   estradiol, the documents state which summary targets were matched (peak,
   peak time, and AUC-derived shape). The resulting `ke` is an effective model
   rate; the observed terminal half-life is listed separately as a limitation.
   The dose is never clamped, and numeric saturation is handled by the fixed
   point layer, not by changing these parameters.

## No model dose ceiling; numeric saturation

There is no per-drug model input ceiling. Within the signed 64-bit microgram
storage range, the recorded dose is evaluated unchanged. If an internal
calculation or the final concentration exceeds the fixed-point range, it
saturates and the displayed value becomes the maximum sentinel
`2147483648.00 pg/mL [capped]`. Negative, malformed, or storage-overflowing
input is rejected, not clamped. Very large doses are not silently replaced by
evidence-range values. See [`../plan/pk-model.md`](../plan/pk-model.md).

## Sublingual 60-minute hold

The 0.0.1 sublingual descriptor records `hold_minutes = 60` as a workflow
assumption. Neither cited source tested a 60-minute hold: Price et al. (1997)
reported tablet dissolution in roughly 1–2 minutes, and Doll et al. (2022)
instructed participants to hold the tablet under the tongue until dissolved.
The model starts absorption at the recorded dose time and applies no extra
lag. If a tablet is swallowed early, the sublingual model may overestimate the
sublingual contribution.

## Evidence protocol applied on 2026-12-31

Searches were run with the `pubmed-search` MCP tools against PubMed. The main
queries included:

- `estradiol oral pharmacokinetics bioavailability women`
- `oral estradiol pharmacokinetics transgender women`
- `sublingual estradiol pharmacokinetics women`
- `sublingual estradiol transgender women pharmacokinetics`
- `testosterone cypionate intramuscular pharmacokinetics`
- `testosterone cypionate population pharmacokinetics`

Article details were fetched for every cited PMID, including integrity flags.
All cited records returned `status: none_found` and no notices at the time of
retrieval. That is not a validity judgement and does not rule out errors or
later notices.

The target population is preferentially transgender people. Where only
cisgender, postmenopausal, or hypogonadal data exist, the evidence document
states the extrapolation. Studies used:

- Oral estradiol: Kuhnz 1993 (absolute bioavailability), Price 1997 (AUC and
  terminal half-life), Doll 2022 (transgender women peak and peak time).
- Sublingual estradiol: Doll 2022 (transgender women peak, peak time, and
  early decline), Price 1997 (AUC/peak shape and terminal half-life).
- Testosterone cypionate IM: Bi 2018 (population PK parameters), Nankin 1987
  (200 mg IM time course), Wilson 2018 (transgender context only; mixed
  cypionate/enanthate and not used for parameter values).

## Common limitations

- One compartment collapses distribution, enterohepatic recycling, and
  metabolite interconversion into one apparent elimination phase.
- Endogenous hormone baseline is not added by the 0.0.1 model. Measured
  concentrations in the cited studies generally include a baseline.
- Different products, doses, assays (RIA vs LC-MS/MS), sampling times, and
  populations are combined only where the individual document states the
  extrapolation.
- No covariate adjustment is applied in 0.0.1. Age, height, weight, and other
  stored profile fields are recorded but do not alter the curve.
- Interindividual variability is large. A single model curve is not a
  prediction for one person.

## Evidence documents

Forecast-capable models (0.0.5):

- [`estradiol_oral.md`](estradiol_oral.md)
- [`estradiol_sublingual.md`](estradiol_sublingual.md)
- [`testosterone_cypionate_im.md`](testosterone_cypionate_im.md)

All other 0.0.5 catalog entries (25 entries: estrogens by gel/patch/injection,
anti-androgens, progestogens, other testosterone routes/gels, and adjuncts) have
a `docs/pk/<drug-id>.md` evidence note. They are explicitly **tracked-only**: the
note records identity, dose units/conversions, safety and limitations, and why
no concentration or effect curve is claimed. `hrt drug show <id>` prints the
reason, and `hrt forecast` skips tracked-only doses with a disclosure note.
Tracked-only does not mean a curve exists; do not infer one from dose records.

## Offline runtime

All formulas, constants, catalog metadata, and evidence notes needed at runtime
are embedded in the local source/binary and local vault. Normal operation makes
no network calls, sends no telemetry, and downloads nothing. Literature search
and verification happen only during development and are recorded in the
evidence documents.
