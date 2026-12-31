# Estradiol, oral (0.0.1 evidence)

## Identity

- Drug: 17β-estradiol (unesterified), oral micronized tablets.
- Dose convention: milligrams of estradiol, converted exactly to integer
  micrograms for storage. This document does not cover estradiol valerate,
  estradiol cypionate, conjugated estrogens, or other esters.
- Route: oral. 0.0.1 predicts estradiol only; estrone is not predicted.
- Evidence reviewed: 2026-12-31. PubMed options and PMID/DOI records were
  retrieved with `pubmed-search`; integrity status for each cited PMID was
  `none_found` (no notices; not a validity judgement).

## Analyte and model

Predicted analyte: **estradiol**. The shared one-compartment first-order
Bateman model from [`README.md`](README.md) is used. First-pass metabolism is
collapsed into `F`; no separate estrone or enterohepatic compartment is
modelled.

## Parameters

Let `D` be micrograms of estradiol and `Tmax = 8 h`. Derivation used the
summary targets `Cmax = 35 pg/mL` at `Tmax` (Doll et al., 2022, transgender
women, 1 mg single oral dose, LC-MS/MS) and `F = 0.049` (Kuhnz et al., 1993,
absolute bioavailability after 4 mg oral versus 0.3 mg IV, 14 women). The
observed `AUC0-24h = 823 pg·h/mL` for 1 mg oral (Price et al., 1997,
postmenopausal women) was used as the total-exposure scale for the effective
fit; the model's AUC0-inf is set to that value, not a claim that the 0–24 h
integral is exact.

| Symbol | Value | Unit | Derivation / source |
|---|---|---|---|
| `F` | `0.049` | dimensionless | 4.9 ± 5.0 % absolute bioavailability; Kuhnz 1993, abstract, based on 4 mg oral dose (PMID 8240460) |
| `V` | `727.283153453544` | L | One-compartment apparent volume: `F * D_ug * 1000 * factor / Cmax` with `D_ug = 1000`, `Cmax = 35 pg/mL`, effective `ka`, `ke`; derived |
| `ka` | `0.181141239460659` | h⁻¹ | Solve `Tmax = ln(ka/ke)/(ka-ke)` for `Tmax = 8 h` and the effective `ke` below |
| `ka` | `5.03170109612940e-5` | s⁻¹ | `0.181141239460659 / 3600` |
| `ke` | `0.0818639539804854` | h⁻¹ | Effective rate chosen so the one-compartment `Cmax/AUC0-inf` ratio equals `35/823 h⁻¹`; derived from Doll 2022 Cmax and Price 1997 AUC |
| `ke` | `2.27399872168015e-5` | s⁻¹ | `0.0818639539804854 / 3600` |
| `lag_seconds` | `0` | s | No lag reported; the Tmax-derived `ka` represents the delayed oral appearance. |
| effective half-life | `8.46706` | h | `ln(2) / ke`; not the reported terminal half-life |
| `hold_minutes` | `0` | min | Not applicable to oral |

At `Tmax` the Bateman factor is `0.519487966752532` and the
`Cmax` from the table is 35.000 pg/mL at 8 h for a 1000 µg dose.

The reported terminal half-life is **20.1 ± 14.2 h** for 1 mg oral in Price
1997. A single exponential cannot match both that terminal phase and the early
peak/AUC shape (enterohepatic recycling and multi-exponential disposition are
collapsed). The model therefore uses the effective `ke` above and treats the
8.47 h effective half-life as a limitation, not as a measured terminal value.

## Domain and bounds

- Evidence doses in the cited studies: 0.5 mg and 1 mg (Price 1997); 2, 4 and
  8 mg (Kuhnz 1993); 1 mg oral in transgender women (Doll 2022). Kuhnz noted
  dose proportionality from 2 to 4 mg but only about 76 % of expected exposure
  at 8 mg, consistent with incomplete absorption at the high dose.
- **No per-drug model input ceiling.** A stored dose is evaluated as recorded.
  Fixed-point overflow auto-formats to the maximum sentinel
  `2147483648.00 pg/mL [capped]`; saturation is not a dose clamp. Negative,
  malformed, or int64-storage-overflowing input is rejected.
- The model is for unesterified oral estradiol tablets. Do not apply it to
  estradiol valerate or other esters without a separate evidence document.

## Assumptions and limitations

- The model predicts the exogenous estradiol contribution; endogenous
  baseline estradiol is not added. Doll 2022 reported a baseline of 24 ± 8
  pg/mL, and measured total concentrations include that baseline.
- Sources differ in population and assay: Kuhnz 1993 is young women with IV
  and oral dosing; Price 1997 is six postmenopausal women with RIA-era
  noncompartmental data and high variability (Cmax 34.0 ± 20.4 pg/mL,
  AUC 823 ± 636 pg·h/mL, half-life 20.1 ± 14.2 h); Doll 2022 is ten
  transgender women measured by LC-MS/MS over 8 h. Combining them is an
  extrapolation and the model is approximate.
- Doll 2022 did not calculate oral half-life or oral clearance because sampling
  stopped at 8 h and reported a statistically significant difference between
  1 h and 8 h oral levels (25 ± 7 vs 35 ± 8 pg/mL).
- First-pass metabolism, enterohepatic recycling, protein binding, SHBG
  changes, liver function, smoking, food, and formulation differences are not
  modelled separately.
- The effective `ke` makes the model's AUC0-24h lower than the Price 0–24 h
  value (the one-compartment AUC0-inf equals 823 pg·h/mL; its 0–24 h portion
  is about 621 pg·h/mL) and underpredicts the late terminal tail. It is
  chosen to keep the documented peak, peak time, and total-exposure scale
  visible without a dose ceiling.
- Model output is not a lab result or medical advice.

## Validation

Targets for a 1 mg (1000 µg) single oral dose:

- Predicted `Cmax = 35.0 pg/mL` at 8 h (Doll 2022 trans women peak).
- Predicted `AUC0-inf = 823 pg·h/mL` by construction; observed Price
  0–24 h AUC = 823 ± 636 pg·h/mL. Model AUC0-24h is approximately
  621 pg·h/mL.
- Predicted exogenous concentrations at 1, 2, 4, 6, 8, 12, 24 h are about
  10.7, 18.8, 29.0, 33.8, 35.0, 32.0, 15.6 pg/mL. Observed Doll total values
  include the approximately 24 pg/mL baseline and are therefore not directly
  comparable to these exogenous-only values.
- Descriptor tests must assert `F = 0.049`, `V = 727.283... L`, the stated
  `ka`/`ke`, `hold_minutes = 0`, and that a 1000 µg dose at 8 h renders
  `35.00 pg/mL` (rounding to hundredths) without a cap flag.

## Covariates

No covariate effect is applied; age, height, and weight are stored only. No
age, weight, height, or other covariate equation from these sources is used in
0.0.1.

## References

1. Kuhnz W, Gansau C, Mahler M. Pharmacokinetics of estradiol, free and total
   estrone, in young women following single intravenous and oral
   administration of 17 beta-estradiol. Arzneimittelforschung.
   1993;43(9):966-973. PMID 8240460. No DOI in the PubMed record. Accessed
   2026-12-31. Integrity: none_found.
2. Price TM, Blauer KL, Hansen M, Stanczyk F, Lobo R, Bates GW. Single-dose
   pharmacokinetics of sublingual versus oral administration of micronized 17
   beta-estradiol. Obstet Gynecol. 1997;89(3):340-345.
   doi:10.1016/S0029-7844(96)00513-3. PMID 9052581. Accessed 2026-12-31.
   Integrity: none_found. Table 1 values used: 1 mg oral Cmax 34.0 ± 20.4
   pg/mL, AUC0-24h 823 ± 636 pg·h/mL, terminal half-life 20.1 ± 14.2 h.
3. Doll E, Gunsolus I, Thorgerson A, Tangpricha V, Lamberton N, Sarvaideo JL.
   Pharmacokinetics of sublingual versus oral estradiol in transgender women.
   Endocr Pract. 2022;28(3):237-242. doi:10.1016/j.eprac.2021.11.081.
   PMID 34781041. Epub 2021-11-13. Accessed 2026-12-31. Integrity:
   none_found. Oral 1 mg: baseline 24 ± 8 pg/mL, Cmax 35 pg/mL at 8 h,
   LC-MS/MS; 10 transgender women; sampling to 8 h.
