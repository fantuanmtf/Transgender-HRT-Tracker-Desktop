# Bounded lab calibration (0.0.3)

This document describes the two bounded, fixed-point calibration methods
shipped in 0.0.3. Calibration is a model display aid, not a diagnostic or a
dosing tool. It never changes recorded doses or lab values, and it never
recommends a dose.

## Scope and inputs

Calibration fits only the modelled analytes: estradiol and testosterone. The
population models are the one-compartment Bateman models in
[`README.md`](README.md), [`estradiol_oral.md`](estradiol_oral.md),
[`estradiol_sublingual.md`](estradiol_sublingual.md), and
[`testosterone_cypionate_im.md`](testosterone_cypionate_im.md). Prolactin,
progesterone, LH, and FSH can be stored as labs but are never fitted.

The inputs are the recorded dose events and the selected analyte's lab results
in the vault. Stored lab values use canonical integer hundredths:

- estradiol and testosterone: `pg/mL` (testosterone `ng/dL` converts exactly
  as `pg/mL = ng/dL * 10`; `ng/mL` converts exactly as `pg/mL = ng/mL * 1000`);
- progesterone and prolactin: `ng/mL`;
- LH and FSH: `mIU/mL`.

A lab is a candidate for calibration when its analyte matches the selected
analyte and its collection time is at or before `--to` (including labs before
`--from`). Labs after `--to` are counted in the data-quality statement and
ignored. A candidate lab is **usable** only when:

1. the measured value is greater than zero;
2. the population model predicts at least one hundredth of a `pg/mL`
   (0.01 pg/mL) at the exact collection time from recorded doses; and
3. that population prediction is not saturated (`[capped]`).

Candidates that fail these rules are shown in the report with an explicit
reason (`measured value is zero`, `no modeled concentration from recorded
doses at collection time`, or `model prediction saturates`). Missing or
mistimed dose history therefore prevents a lab from constraining the fit; it
is not silently dropped. A separate dose snapshot is not stored.

Forecast predictions are evaluated at the exact lab collection time using the
same fixed-point summation and saturation path as `hrt forecast` and its lab
overlay. Calibration multiplies or adjusts predictions at evaluation time; it
does not change the population model parameters stored with the drug
descriptors.

## Methods

The method is always selected explicitly with `hrt calibrate --method`.
There is no default, no alias, and no fallback to another method.

### `exposure` (single exposure multiplier)

One dimensionless factor `s` multiplies the predicted concentration for the
selected analyte:

```text
P_j(s) = s * P_population(t_j)
```

The factor is parameterised on a base-2 log scale,
`t_s = log2(s)`. It is bounded to `s in [0.25, 4]` (`t_s in [-2, 2]`) with a
truncated prior `t_s ~ N(0, 0.75^2)`. The grid has 257 points from `-2` to
`+2` in steps of `1/64` log2 units (about 1.1% multiplicative resolution).
This method represents a single apparent exposure/amplitude scaling (for
example an effective inverse volume or bioavailability factor).

### `exposure-ke` (exposure and elimination-rate multipliers)

Two dimensionless factors are fitted together:

- `s`, exactly as above, multiplies the predicted concentration;
- `k` multiplies the elimination rate constant `ke` of every drug that
  contributes to the selected analyte (`ke' = k * ke`), while `ka`, `F`, `V`,
  and `lag` remain unchanged. The effective half-life is multiplied by
  `1/k`.

Here `t_s = log2(s)` is bounded to `[-2, 2]` with prior
`t_s ~ N(0, 0.75^2)`, and `t_k = log2(k)` is bounded to `[-1, 1]`
(`k in [0.5, 2]`) with prior `t_k ~ N(0, 0.50^2)`. The grid is the 257-point
`t_s` grid crossed with a 65-point `t_k` grid in steps of `1/32` log2 units
(about 2.2% multiplicative resolution in `k`; 16,705 grid points total).

Both methods use the default observation model of 30% relative error and the
fixed-point objective described below. The priors are truncated at the hard
bounds; no candidate outside the bounds is evaluated, and calibrated
predictions are never extrapolated beyond them.

### Priors are algorithm settings, not new PK parameters

The prior widths and bounds are conservative calibration assumptions informed
by the large between-person variability already documented for these models:
the shared model notes in [`README.md`](README.md) state that
interindividual variability is large; [`estradiol_oral.md`](estradiol_oral.md)
reports wide variability (for example Cmax 34.0 ± 20.4 pg/mL, AUC 823 ± 636,
terminal half-life 20.1 ± 14.2) and [`testosterone_cypionate_im.md`](testosterone_cypionate_im.md)
notes that Bi 2018 reports inter-individual variability on `Ka`, `CL`, and
`V`. The 90% prior intervals implied by the log-normal priors are
approximately 0.43×–2.34× for `s` and 0.57×–1.77× for `k`. These values are
not estimated clinical PK parameters or performance guarantees; they are
regularisation settings chosen so sparse lab sets cannot produce
overconfident fits. Any change to them requires updating this document and
reviewing the synthetic-recovery and refusal tests.

## Fixed-point likelihood and posterior

All computation uses the project's integer-only Q32.32 fixed point (`Fp`) and
128-bit intermediate helpers. No `float` or `double` participates in fitting,
weights, factor conversion, intervals, or rendering. Parameters live on a
uniform base-2 log grid; grid factors are computed with the existing
fixed-point exponential as `factor = fp_exp(t * ln 2)`, so no floating-point
logarithm is needed.

For each usable lab `j` with measured `M_j` (pg/mL) and candidate prediction
`P_j(theta)` (pg/mL), the observation residual is:

```text
e_j = (P_j(theta) - M_j) / (0.30 * M_j)
```

The magnitude of each residual is clamped to 100 before squaring to keep
extreme inputs finite. The objective is

```text
Q(theta) = sum_j e_j^2 + (t_s / 0.75)^2                 # exposure
Q(theta) = sum_j e_j^2 + (t_s / 0.75)^2 + (t_k / 0.50)^2  # exposure-ke
```

A grid candidate is invalid if any usable-lab prediction is non-positive or
saturated (for example, extreme doses or scales); invalid candidates are not
scored. If no valid candidate exists, calibration refuses.

The point estimate is the grid candidate with the smallest `Q`. Relative
posterior weight for a valid grid candidate is proportional to

```text
w = exp(-(Q - Q_min) / 2)
```

with the minimum-`Q` candidate having weight 1. Weights are normalised across
the grid. For `exposure-ke`, marginal weights for `s` and `k` are obtained by
summing over the other factor. The reported 90% uncertainty intervals are the
central discrete 5th and 95th percentiles of those normalised marginal
weights, converted back to multiplicative factors with `fp_exp`. For
`exposure-ke` these are separate marginal intervals, not a joint confidence
region. Intervals are model-based posterior summaries, not clinical
confidence intervals. Factors and interval endpoints are rendered with three
decimal places using integer fixed-point formatting.

If the point estimate or either 90% interval endpoint lies at or within one
grid step of a prior bound, the fit is kept and a bound warning is shown.
Bound contact alone does not cause refusal and does not authorize
extrapolation.

## Identifiability and refusal

Calibration refuses when the data cannot support the selected method. The
refusal checks, in order, are:

1. **Minimum usable labs:** `exposure` needs at least 2 usable labs;
   `exposure-ke` needs at least 4 usable labs.
2. **Distinct collection times:** `exposure-ke` additionally needs at least 2
   distinct usable collection times.
3. **Valid grid:** at least one grid candidate must have finite in-range
   predictions for every usable lab.
4. **Interval width:** for every fitted factor, the central 90% marginal
   interval width must be at most 50% of the allowed `t` range:
   `<= 2.0` log2 for `t_s` (range width 4) and `<= 1.0` log2 for `t_k`
   (range width 2). A wider interval names the factor, width, and limit in
   the refusal reason.

A single usable lab has no residual degrees of freedom for `exposure`, so the
minimum is 2. The two-factor method needs enough information to separate an
amplitude from an elimination-rate change; four labs across at least two
collection times are required, and the interval-width rule refuses
shape-uninformative data even when the count threshold is met.

A refusal is a normal, successful assessment (exit status 0). The report
shows the population prior curve, the measured lab table with used/excluded
reasons, and `Calibration refused: <reason>`. It shows no factor estimate and
no calibrated curve. On acceptance the report shows the prior curve, the
calibrated curve, measured points at their exact collection times, factor
estimates and 90% marginal intervals, bound warnings when applicable, and a
data-quality statement with usable/excluded/ignored counts. Every calibration
report ends with the project disclaimer:

`Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.`

Calibration is read-only: the vault bytes, stored doses, and stored lab values
are unchanged on both acceptance and refusal. The report states this
explicitly. No dose advice, ranking, or change is produced.

## Limitations

- The underlying models are one-compartment Bateman models with no endogenous
  hormone baseline and no covariate adjustment; calibration cannot correct
  missing model structure, non-model drugs, or unrecorded doses.
- Sparse or poorly timed labs may not identify even one multiplier; the
  method refuses rather than fitting an unconstrained curve.
- The 30% relative observation model and Gaussian priors are deliberate
  conservative simplifications; real lab assay error, collection timing
  error, and model misspecification are not separately estimated.
- The base-2 grid is discrete (about 1.1% resolution for `s` and 2.2% for
  `k`), so estimates and interval endpoints are quantised to the grid.
- Intervals are marginal model-based summaries, not clinical confidence
  intervals and not a joint region for `exposure-ke`.
- A calibrated curve is one model interpretation of the recorded data, never
  a single "true level", and is not medical advice.
