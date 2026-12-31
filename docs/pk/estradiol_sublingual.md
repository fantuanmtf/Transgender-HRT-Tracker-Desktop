# Estradiol, sublingual (0.0.1 evidence)

## Identity

- Drug: 17β-estradiol (unesterified), micronized tablet held under the tongue.
- Dose convention: milligrams of estradiol, converted exactly to integer
  micrograms. This document does not cover buccal troches, estradiol esters,
  or products designed specifically for sublingual use (the cited studies used
  oral estradiol tablets sublingually).
- Route: sublingual. 0.0.1 predicts estradiol only; estrone is not predicted.
- Evidence reviewed: 2026-12-31 via `pubmed-search`; cited PMIDs had integrity
  status `none_found` (no notices; not a validity judgement).

## Analyte and model

Predicted analyte: **estradiol**. Shared one-compartment first-order Bateman
model from [`README.md`](README.md). Absorption is represented by one apparent
`ka`; distribution, mucosal transfer, and enterohepatic recycling are not
separate compartments.

## Parameters

The trans-specific peak target is `Cmax = 144 pg/mL` at `Tmax = 1 h` for a
1 mg (1000 µg) sublingual dose in transgender women (Doll et al., 2022,
LC-MS/MS). The peak-to-AUC shape is taken from Price et al. (1997) Table 1 for
1 mg sublingual (`Cmax = 451 ± 162 pg/mL`, `AUC0-24h = 2109 ± 1031
pg·h/mL`): `Cmax / AUC = 451 / 2109 = 0.2138454244 h⁻¹`. Solving the
Bateman `Tmax` and peak/AUC equations gives effective rates below. True
sublingual bioavailability is not separately identifiable from these data, so
`F = 1` is a convention and `V` is the apparent `V/F`.

| Symbol | Value | Unit | Derivation / source |
|---|---|---|---|
| `F` | `1` | dimensionless | Convention: true absolute sublingual bioavailability is not reported by the cited studies; apparent `V/F` is reported in the `V` row |
| `V` (apparent `V/F`) | `5226.96709842706` | L | `F * D_ug * 1000 * factor / Cmax` with `D_ug = 1000`, `Cmax = 144 pg/mL`, `factor = 0.752683262173496` at `Tmax` |
| `ka` | `2.43066792808345` | h⁻¹ | Solve `Tmax = ln(ka/ke)/(ka-ke)` for `Tmax = 1 h` and the `ke` below |
| `ka` | `0.000675185535578736` | s⁻¹ | `2.43066792808345 / 3600` |
| `ke` | `0.284110774237528` | h⁻¹ | Solve `ke * factor(ke, ka(ke)) = 451/2109 h⁻¹` with `Tmax = 1 h`; effective one-compartment rate from Price 1997 shape |
| `ke` | `7.89196595104244e-5` | s⁻¹ | `0.284110774237528 / 3600` |
| `lag_seconds` | `0` | s | No lag is applied; absorption starts at the recorded dose time. |
| `hold_minutes` | `60` | min | 0.0.1 workflow requirement, not a parameter measured by the cited studies (see below) |
| effective half-life | `2.43971` | h | `ln(2) / ke`; not the reported terminal half-life |

The reported terminal half-life after 1 mg sublingual in Price 1997 is
**18.0 ± 2.5 h**. The observed trans curve is biphasic (rapid early decline
followed by an approximately 40 pg/mL plateau by 8 h), which a single
exponential cannot fit. The model therefore uses an effective `ke` tied to
Price's peak/AUC ratio and records the mismatch explicitly.

## Domain and bounds

- Evidence doses: 0.25, 0.5 and 1 mg sublingual (Price 1997); 1 mg
  sublingual in transgender women (Doll 2022). Dose ranges above this are not
  directly studied but are evaluated without a per-drug ceiling.
- **No per-drug model input ceiling.** Within the int64 microgram storage
  range a stored dose is evaluated as recorded; fixed-point overflow
  auto-formats to `2147483648.00 pg/mL [capped]`. Negative, malformed, or
  storage-overflowing input is rejected.
- **60-minute hold:** Doll 2022 instructed participants to hold the tablet
  under the tongue until it dissolved; Price 1997 reported dissolution in
  roughly 1–2 minutes. Neither study tested a 60-minute hold. The descriptor
  records `hold_minutes = 60` as a workflow assumption, applies no additional
  lag, and does not claim the source measured that hold. If the tablet is
  swallowed early, the sublingual model may overestimate the sublingual
  contribution.
- Only unesterified micronized estradiol tablets are covered.

## Assumptions and limitations

- The model predicts the exogenous estradiol contribution; baseline estradiol
  is not added. Doll 2022 reported baseline 24 ± 8 pg/mL, and its total
  concentrations include that baseline.
- Populations and assays differ: Doll 2022 is ten transgender women with
  LC-MS/MS over 0–8 h; Price 1997 is six postmenopausal women with
  noncompartmental analysis over 0–24 h. Absolute exposure in transgender
  women was not reported over 24 h.
- One-compartment limitation: with the parameters above, the model gives
  approximately 144, 121, 92, 70, 39 and 22 pg/mL at 1, 2, 3, 4, 6 and 8 h.
  Doll 2022 reported approximately 144, 67, 47, 41, and 42 pg/mL at 1, 2, 3,
  4 and 8 h (total, including baseline). The model therefore overpredicts the
  2–4 h concentrations and underpredicts the late plateau; the terminal
  half-life is longer than the effective 2.44 h value.
- The Price peak/AUC shape gives an apparent one-compartment AUC0-inf of about
  673 pg·h/mL for the 144 pg/mL trans peak (Price AUC 2109 scaled by
  144/451); no trans-specific 0–24 h AUC was available to check it.
- Sublingual administration in Doll produced a 4-fold higher 1 h peak than
  oral, a 1.8-fold higher AUC0-8, and no difference at 8 h; the model does not
  model E1 conversion, saliva, swallowing, or tablet formulation.
- Model output is not a lab result or medical advice.

## Validation

Targets for a 1 mg (1000 µg) single sublingual dose:

- Predicted `Cmax = 144.0 pg/mL` at 1 h (Doll 2022 transgender peak).
- Predicted Price-shape ratio `Cmax / AUC0-inf = 451 / 2109` (effective
  exposure scale 673 pg·h/mL when scaled to the 144 pg/mL peak).
- The shape mismatch at 2–4 h and the 8 h plateau is documented above and
  must not be hidden by a narrow test that checks only the peak.
- Descriptor tests must assert `F = 1`, apparent `V = 5226.967... L`, the
  stated `ka`/`ke`, `hold_minutes = 60`, and that a 1000 µg dose at 1 h
  renders `144.00 pg/mL` without a cap flag.

## Covariates

No covariate effect is applied; age, height, and weight are stored only. The
cited studies did not provide a covariate equation used by 0.0.1.

## References

1. Price TM, Blauer KL, Hansen M, Stanczyk F, Lobo R, Bates GW. Single-dose
   pharmacokinetics of sublingual versus oral administration of micronized 17
   beta-estradiol. Obstet Gynecol. 1997;89(3):340-345.
   doi:10.1016/S0029-7844(96)00513-3. PMID 9052581. Accessed 2026-12-31.
   Integrity: none_found. Table 1 used: 1 mg sublingual Cmax 451 ± 162 pg/mL,
   Tmax ≤1 h, AUC0-24h 2109 ± 1031 pg·h/mL, terminal half-life 18.0 ± 2.5 h;
   tablet dissolution about 1–2 minutes.
2. Doll E, Gunsolus I, Thorgerson A, Tangpricha V, Lamberton N, Sarvaideo JL.
   Pharmacokinetics of sublingual versus oral estradiol in transgender women.
   Endocr Pract. 2022;28(3):237-242. doi:10.1016/j.eprac.2021.11.081.
   PMID 34781041. Epub 2021-11-13. Accessed 2026-12-31. Integrity:
   none_found. 1 mg sublingual in 10 transgender women, LC-MS/MS; peak
   144 pg/mL at 1 h; 2 h 67 ± 33, 3 h 47 ± 21, 4 h 41 ± 14, 8 h 42 ± 14
   pg/mL; baseline 24 ± 8 pg/mL; AUC0-8 1.8-fold oral; tablet held until
   dissolved.
