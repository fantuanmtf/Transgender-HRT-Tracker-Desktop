# Age-dependent baseline testosterone (PD)

## Identity

Population endogenous total testosterone baseline by age used only by the
opt-in PK/PD forecast (`hrt forecast --pd`) and PD calibration. It is a
population average curve, not an individual diagnosis, reference range, or
treatment target, and it is not used in the standard exogenous-only forecast.

## Evidence source

Khairullah A, Klein LC, Ingle SM, et al. "Testosterone trajectories and
reference ranges in a large longitudinal sample of male adolescents." PLoS
One. 2014;9(9):e108838. PMID 25268961. DOI 10.1371/journal.pone.0108838.
PMC4182562. Accessed 2027-01-01. Integrity check: `none_found` at access time.

Table 2 of the paper reports pooled weighted mean total testosterone by age
band (nmol/L):

| Age band (years) | Midpoint (years) | Mean total T (nmol/L) | n |
|---|---:|---:|---:|
| 6-7 | 6.5 | 0.74 | 123 |
| 8-9 | 8.5 | 0.68 | 217 |
| 10-11 | 10.5 | 2.14 | 403 |
| 12-13 | 12.5 | 8.03 | 781 |
| 14-15 | 14.5 | 13.46 | 890 |
| 16-17 | 16.5 | 16.93 | 538 |
| 18-19 | 18.5 | 16.70 | 381 |

The paper also reports ALSPAC longitudinal adjusted means at exact ages
(9.82, 11.69, 13.81, 15.38, 17.70 years), which are not used here because the
implementation uses the pooled weighted band means above.

## Model and units

- Convert nmol/L to ng/dL with the conventional testosterone molar conversion
  factor 28.84 (ng/dL = nmol/L x 28.84); ng/dL to pg/mL is x 10.
  Combined: pg/mL = nmol/L x 288.4.
- Fixed-point implementation uses exact rational constants for the table
  above; no floating-point arithmetic is used in prediction.
- Interpolate linearly between adjacent band midpoints from 6.5 through 18.5
  years. Clamp below 6.5 and above 18.5 years to the 6.5 and 18.5-year values
  respectively and set an `age_extrapolated` warning. The adult >18.5 use is a
  documented extrapolation of the oldest pooled band, not a new clinical
  claim.
- If the profile has a nonzero `baseline_testosterone_pg_ml` override, that
  value replaces the age lookup and the baseline source is `profile`. The
  override uses the same pg/mL hundredths range as testosterone labs.
- Gonadectomy context: intact or hysterectomy-only uses baseline x HPG axis
  factor R(t); complete gonadectomy uses the fixed 20 ng/dL (200.00 pg/mL)
  adrenal floor independent of R(t). Ovarian estradiol is not modeled.

## Domain, assumptions, and limitations

- Source population: mostly cisgender male adolescents in a pooled sample;
  extrapolation to transgender adolescents or to suppressed gonadal function
  has not been validated.
- The curve is a population mean only. Individual variation is large and the
  baseline is intended as a prior/starting point, not a measured truth.
- The age is stored as whole years in the profile; interpolation uses the
  integer age and the fixed band midpoints.
- The 30-day PD warm-up cap and population dynamics constants (`docs/pk/pkpd.md`)
  are model assumptions; results are not clinical predictions.
- No dose advice is produced. Model output is labelled as a model estimate.
