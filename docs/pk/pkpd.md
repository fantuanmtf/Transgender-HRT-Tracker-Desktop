# Fixed-point PK/PD extensions (0.1.0)

This document describes the opt-in physiology overlay used by
`hrt forecast --pd` and PD-aware calibration. Standard `hrt forecast` remains
the exogenous-only fixed-point PK forecast. All population PD prediction is
fixed-point (`Fp`/`i128`); only the later `include/hrt/infer/` calibration
layer may use doubles to solve inference equations, and displayed calibrated
curves are still fixed-point predictors scaled by quantized fixed-point
factors.

## Formulae collected from Oyama HRT Tracker

Formulas are adapted from the user's prior proposals in
SmirnovaOyama/Oyama-s-HRT-Tracker: issue #260 (master PK/PD formulae), issue
#268 (modular organization), PR #210 (testosterone trajectory, baseline
entry, gonadectomy toggle), PR #208 (E2-mediated endogenous T suppression),
PR #206 (anti-androgen gap analysis), and PR #203 (dynamic SHBG), plus the
PubMed evidence reviewed 2027-01-01:

- Narinx et al. 2022 SHBG/free-hormone review, PMID 36205798.
- Review of binding stoichiometry/affinity assumptions, PMID 28673039.
- van der Sluis et al. 2023 gonadectomy and adrenal androgens, PMID 36201493.
- Misakian et al. 2025 injectable estradiol monotherapy suppression, PMID
  40639470.
- Khairullah et al. 2014 age testosterone baseline, PMID 25268961
  (see `age_testosterone.md`).

These population PD constants are conservative model assumptions collected
from the referenced implementation and are not new clinical PK parameters or
individual treatment targets. The model is not validated against a
prospective transgender cohort.

## Integration and warm-up

State is initialized at `t0 = max(earliest E2 dose at or before from, from -
30 days)` when an E2 dose exists at or before `from`; otherwise `t0 = from`.
At `t0`, HPG axis factor `R = 1` and SHBG `S = S0 = 40 nmol/L`. Dose history
older than the 30-day warm-up cap does not initialize state.

Integrate from `t0` across `from` and the forecast window on internal steps of
at most 1 hour (`min(1 hour, remaining time)`), evaluating fixed-point PK at
each internal step and using the start-of-step concentrations for the
step-exact targets below. Output rows sample the state at their exact times,
so a large output step never skips internal doses. Concentrations are
fixed-point; no floating-point arithmetic is used.

## HPG axis and endogenous testosterone

- Effective E2 input `E = rho * exogenous total E2`; population `rho = 1`
  (only full-bayes PD calibration fits latent `rho`).
- `R(0) = 1`, `kIn = kOut = 1/24 h^-1`, `imax = 0.95`, `IC50 = 50 pg/mL`.
- `target = 1 - imax * E / (IC50 + E)`.
- Step-exact `R_next = target + (R - target) * exp(-kOut * dt)`.

Endogenous total testosterone:

- `none` or `hysterectomy_only`: `baseline * R(t)`.
- `gonadectomy`: fixed adrenal floor `20 ng/dL = 200.00 pg/mL`, independent of
  `R(t)`.
- `baseline` comes from the profile override if nonzero, otherwise the
  Khairullah 2014 age baseline in `age_testosterone.md`.
- Total T = exogenous predicted T + endogenous predicted T (multiplied by a
  latent `aa` factor only inside full-bayes PD calibration when fitted).
- Ovarian estradiol production is not modeled; total E2 is exogenous only.

## Dynamic SHBG

- Baseline `S0 = 40 nmol/L`; turnover half-life 168 h, `k = ln(2)/168 h`.
- Route classification: oral E2 counts as oral; sublingual, buccal, and all
  injectable/transdermal routes count as parenteral.
- Oral induction `Emax_o = 3`, `EC50_o = 75 pg/mL`, hill 1.
- Parenteral induction `Emax_p = 2`, `EC50_p = 500 pg/mL`, hill 1.
- With `u_o = C_oral/EC50_o` and `u_p = C_parenteral/EC50_p`,
  `rise = (Emax_o*u_o + Emax_p*u_p)/(1 + u_o + u_p)`.
- T suppression `smax = 0.4`, `SC50 = 600 ng/dL`, hill 1:
  `Tfactor = 1 - smax * (T_total/SC50)/(1 + T_total/SC50)`, where `T_total` is
  total predicted T in ng/dL.
- Target `S_target = S0 * (1 + rise) * Tfactor`;
  `S_next = S_target + (S - S_target) * exp(-k * dt)`.

For free-hormone display, use the latest SHBG lab at or before the current
time when present; otherwise use dynamic predicted SHBG. Likewise use the
latest albumin lab at or before the time, otherwise default `4.3 g/dL`
(`43 g/L`). Dynamic SHBG is a model estimate, not measured truth.

## Free and bioavailable estradiol

Södergård-style mass action (`K_SHBG = 3.14e8 L/mol`, `K_alb = 4.21e4 L/mol`,
one SHBG site, albumin molar mass 66500 g/mol, E2 molar mass 272.38 g/mol):

`E2_total = f + [SHBG_sites] * K_SHBG * f / (1 + K_SHBG * f)
            + [Alb] * K_alb * f / (1 + K_alb * f)`

where concentrations are mol/L. Solve the monotone equation for free `f` in
fixed point (Newton/bisection to bounded tolerance). Report free E2 and
bioavailable E2 = `free * (1 + K_alb * [Alb])`.

## Free and bioavailable testosterone (Vermeulen)

- `T_nmol/L = T_ng/dL / 28.84`, with `T_ng/dL = T_pg/mL / 10`.
- `SHBG` in nmol/L; albumin sites `= (albumin_g/dL * 10 * 1e9) / 66500`
  nmol/L.
- `K_SHBG = 1.0 L/nmol`, `K_alb = 3.6e-5 L/nmol`.
- `albFactor = K_alb * albSites`.
- `a = K_SHBG * (1 + albFactor)`.
- `b = 1 + K_SHBG * SHBG + albFactor - K_SHBG * T`.
- `free_T = (-b + sqrt(b*b + 4*a*T)) / (2*a)`.
- `bioavailable_T = free_T * (1 + albFactor)`.
- Convert free/bioavailable nmol/L back to pg/mL with `x 28.84 x 10`.

Fixed-point square root uses binary digit-by-digit integer sqrt. Test values are
compared with analytic expectations within fixed-point rounding tolerance.

## CLI and warnings

`hrt forecast --pd` keeps the standard E2/T forecast table unchanged and
prints a second table:

`TIME (UTC) | SHBG (nmol/L) | E2 FREE (pg/mL) | E2 BIO (pg/mL) | T TOTAL (pg/mL) | T FREE (pg/mL) | T BIO (pg/mL)`

It prints warnings when the age baseline is extrapolated outside 6.5-18.5
years, notes population `rho = 1`, states that antiandrogen effects are not
predicted by this forecast (use `calibrate --pd`), and notes that no
endogenous ovarian estradiol is modeled. The exact model disclaimer remains
the final line. Tracked-only doses still produce the tracked-only note and
are not included in PD calculations. No dose advice is produced.
