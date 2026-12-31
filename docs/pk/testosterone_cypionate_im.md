# Testosterone cypionate, intramuscular (0.0.1 evidence)

## Identity

- Drug: testosterone cypionate in an injectable oil depot.
- Dose convention: milligrams of **testosterone cypionate ester**, not
  milligrams of testosterone base. No ester-mass conversion is applied. This
  document does not cover testosterone enanthate, undecanoate, subcutaneous
  injection, gels, patches, or pellets.
- Route: intramuscular (IM). 0.0.1 predicts total testosterone.
- Evidence reviewed: 2026-12-31 via `pubmed-search`; cited PMIDs had integrity
  status `none_found` (no notices; not a validity judgement).

## Analyte and model

Predicted analyte: **testosterone**. Shared one-compartment first-order
Bateman model from [`README.md`](README.md): first-order release from the
injection depot into one compartment with first-order elimination. Ester
hydrolysis, oil depot release, and injection-site absorption are collapsed
into one apparent `ka`. Endogenous testosterone secretion is not included.

## Parameters

Bi et al. (2018) fitted a linear one-compartment model with first-order
absorption to 31 healthy male volunteers receiving weekly testosterone
cypionate 100, 250, or 500 mg for 14 weeks, with rich sampling after the last
active injection. They reported `CL/F = 2.6 kL/day`, `V/F = 14.4 kL`, and
`Ka = 1.22 day⁻¹` (Table 2). `F` was not separately identified because only
extra-vascular dosing was modelled; we set `F = 1` as a convention and report
`V` as the apparent `V/F`.

| Symbol | Value | Unit | Derivation / source |
|---|---|---|---|
| `F` | `1` | dimensionless | Convention; `CL/F` and `V/F` are the reported apparent parameters (Bi 2018, Table 2) |
| `V` (apparent `V/F`) | `14400` | L | `14.4 kL` from Bi 2018, Table 2 |
| `ka` | `1.22` | day⁻¹ | Bi 2018, Table 2 |
| `ka` | `1.41203703703704e-5` | s⁻¹ | `1.22 / 86400` |
| `ke` | `0.180555555555556` | day⁻¹ | `CL/F / (V/F) = 2.6 / 14.4`; Bi 2018 Table 2 (`CL/F` 2.6 kL/day) |
| `ke` | `2.08976337448560e-6` | s⁻¹ | `(2.6 / 14.4) / 86400` |
| `lag_seconds` | `0` | s | No lag reported; first-order depot absorption is represented by `ka`. |
| `hold_minutes` | `0` | min | Not applicable |
| derived half-life | `3.83897` | days | `ln(2) / ke`; Bi 2018 reported median post hoc half-life `4.05 days` |

The paper's Table 2 gives `CL/F = 2.6 kL/day` (bootstrap 95% CI 2.42–2.80)
and `V/F = 14.4 kL` (95% CI 11.9–17.6). `Ka` had wide uncertainty
(95% CI 0.785–2.67 day⁻¹). The model's half-life (`3.84 d`) is close to the
reported median post hoc half-life (`4.05 d`).

## Domain and bounds

- Evidence dose range: 100, 250, and 500 mg testosterone cypionate
  intramuscularly once weekly for 14 weeks in the population model; 200 mg IM
  single-dose observations in hypogonadal men (Nankin 1987); a transgender
  pilot used stable IM testosterone cypionate or enanthate (Wilson 2018).
- **No per-drug model input ceiling.** The stored dose is evaluated as
  recorded; fixed-point overflow auto-formats to the maximum sentinel
  `2147483648.00 pg/mL [capped]`. Negative, malformed, or int64-overflowing
  input is rejected.
- The model is for IM testosterone cypionate dosed as ester milligrams. It
  must not be applied unchanged to testosterone enanthate, undecanoate,
  subcutaneous injections, or transdermal products.

## Assumptions and limitations

- **Population:** the parameter source is healthy cisgender men, not
  transgender men. The transgender pilot (Wilson 2018) used a mixture of
  cypionate and enanthate and reported only dose-normalized exposure; it is
  context, not the parameter source.
- **Endogenous testosterone:** Bi 2018 included an endogenous testosterone
  secretion term in its PK/PD model. The 0.0.1 `bateman` kernel has no
  baseline secretion; its output is the exogenous component only. This is
  most visible at trough and before suppression of endogenous production.
- **Ester dose:** the source doses are testosterone cypionate amounts in mg;
  no conversion to testosterone base is made. Using base-equivalent mg would
  produce different numbers.
- **Product and route:** oil vehicle, injection site, needle technique,
  absorption rate, and formulation differences are not modelled. `ka` has
  wide between-subject variability; the source reports inter-individual
  variability on `Ka`, `CL`, and `V`.
- **Covariates:** the source identified baseline weight, albumin, and their
  changes as covariates. Their full equations and coefficients are not
  implemented in 0.0.1.
- **Model output is not a lab result or medical advice.**

## Validation

For a 200 mg (200000 µg) single IM dose in the 0.0.1 model:

- Predicted `Tmax` = `ln(ka/ke)/(ka-ke)` = about **1.84 days** (44 h), in the
  day 2–5 peak window reported after 200 mg IM in 11 hypogonadal men
  (Nankin 1987). Nankin reported a threefold rise in total testosterone,
  peak values on days 2–5, and decline toward basal by days 13–14.
- Predicted exogenous peak = about **9966 pg/mL (9.97 ng/mL)** at 1.84 days.
  Nankin's abstract reports relative changes, not an absolute mean peak, so
  this is a shape/time check rather than an exact concentration comparison.
- Predicted dose-normalized AUC0-inf for 200 mg is about
  **1.33 nmol·day/L/mg** after converting the model output with testosterone
  molecular weight 288.42. Wilson 2018 reported mean IM dose-normalized
  AUC of **1.9 ± 0.6 nmol·days/L/mg** in 14 transgender men on stable IM
  testosterone; the model is in the same range and about 30 % lower.
- Predicted average exogenous concentration at steady state for 100 mg/week
  is about 5495 pg/mL (5.49 ng/mL) from `F*D/(CL*tau)`.
- Descriptor tests must assert `F = 1`, `V = 14400 L`, the stated `ka`/`ke`,
  `hold_minutes = 0`, and a single 200 mg dose peaking near 2 days at about
  10 ng/mL (within a documented tolerance). Forecast tests must not expect an
  endogenous baseline.

## Covariates

No covariate effect is applied; age, height, and weight are stored only.
Bi 2018 reported weight and albumin effects, but their equations are not
implemented in 0.0.1 and no unsupported scaling is substituted.

## References

1. Bi Y, Perry PJ, Ellerby M, Murry DJ. Population
   pharmacokinetic/pharmacodynamic modeling of depot testosterone cypionate in
   healthy male subjects. CPT Pharmacometrics Syst Pharmacol.
   2018;7(4):259-268. doi:10.1002/psp4.12287. PMID 29436172; PMCID
   PMC5915615. Accessed 2026-12-31. Integrity: none_found. Table 2 used:
   CL/F 2.6 kL/day, V/F 14.4 kL, Ka 1.22 day⁻¹; median post hoc half-life
   4.05 days; 31 healthy men, 100/250/500 mg/week for 14 weeks.
2. Nankin HR. Hormone kinetics after intramuscular testosterone cypionate.
   Fertil Steril. 1987;47(6):1004-1009. PMID 3595893. Accessed 2026-12-31.
   Integrity: none_found. 11 hypogonadal men, 200 mg IM; peak days 2–5,
   decline toward basal by days 13–14.
3. Wilson DM, Kiang TKL, Ensom MHH. Pharmacokinetics, safety, and patient
   acceptability of subcutaneous versus intramuscular testosterone injection
   for gender-affirming therapy: a pilot study. Am J Health Syst Pharm.
   2018;75(6):351-358. doi:10.2146/ajhp170160. PMID 29367424. Accessed
   2026-12-31. Integrity: none_found. Transgender context only: 14
   transgender men, mixed testosterone cypionate/enanthate IM, mean
   dose-normalized AUC 1.9 ± 0.6 nmol·days/L/mg; not used for parameter
   values.
