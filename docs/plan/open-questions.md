# Open Questions and Decisions

Items here are either unsettled or resolved during planning. Each entry states
what is being assumed by the current plans, why the answer matters, and when it
is needed. When answered, replace the proposed default with the decision and
date, and update affected documents/plans.

| ID | Question | Status / needed by | Decision or proposed default |
|---|---|---|---|
| OQ-01 | Is 0.0.1 only the core CLI slice, with `key init`/encryption in 0.0.2? | Resolved 2026-12-31 | Yes: 0.0.1 is the core CLI only; crypto, journal, labs/fit are later milestones |
| OQ-02 | Estradiol dose ceilings and sublingual hold? | Resolved 2026-12-31 | No per-drug dose ceilings; keep the 60-minute sublingual hold requirement; very large results auto-saturate/format with `[capped]` |
| OQ-03 | Does "one caliper = 25 g" mean a 25 g tube or a 25 g application? | Resolved 2026-12-31 (evidence) | Literature supports 0.06% gel 1.25 g = 0.75 mg and 2.5 g = 1.5 mg estradiol; "one caliper" is likely 2.5 g / 1.5 mg, not 25 g or 25 mg; product-specific conversion still required |
| OQ-04 | Should age, height, and weight affect 0.0.1 curves? | Resolved 2026-12-31 | Store them only; no covariate is applied without cited model evidence |
| OQ-05 | Own RSA mode companion primitives? | Resolved 2026-12-31 | Own hybrid AES-256-GCM + RSA-4096-OAEP-SHA-256, with owned SHA-256/512, HMAC, PBKDF2; external GnuPG and OpenSSL modes also supported |
| OQ-06 | What should the duress password do? | Resolved 2026-12-31 | Wipe the hrt vault store: CSPRNG overwrite, then truncate/unlink fallback if overwrite is infeasible; no decoy vault |
| OQ-07 | In GnuPG PQC mode, does `key init` use an existing recipient key or create one? | Resolved 2026-12-31 | Select an existing PQC-capable recipient fingerprint, validated by trial encryption with `--require-pqc-encryption`; no silent key creation |
| OQ-08 | What exactly is the "big integer factorisation / puzzle" entropy interaction and where is it used? | Resolved 2026-12-31 (deferred) | 0.0.2 uses OS CSPRNG + PBKDF2 only; any future interactive entropy ceremony must remain supplemental and never replace the OS RNG |
| OQ-09 | What exactly may lab calibration fit, and with what data? | Resolved 2026-12-31 | Two user-selectable bounded methods: `exposure` (one multiplier `s`) and `exposure-ke` (`s` plus elimination multiplier `k`); fixed-point log2 grids, stated bounds/priors, minimum labs/times and interval-width refusal; show prior, calibrated curve, measurements, 90% marginal intervals, data quality; read-only, no dose advice; broader fits need their own design/evidence |
| OQ-10 | Should anti-androgens and other non-hormone drugs get concentration forecasts or tracking only? | Resolved 2027-01-01 | Tracked-only in 0.0.5 unless a defensible concentration model exists; never fake T-suppression curves. 0.0.5 ships 3 forecast models and 25 explicit tracked-only entries; forecast skips tracked-only doses with a disclosure note. Anti-androgen effect/PK modelling and PD sensitivity are handled separately by the approved 2027-01-01 design, not by fabricated curves |
| OQ-11 | Does "receive five issues then RC" mean five issues received, or five resolved? | Open, before public 0.0.9 release | Five user issues triaged; RC branch then fixes accepted issues; clarify whether unresolved count |
| OQ-12 | How should 0.0.1 present very large values? | Resolved 2026-12-31 | No model input ceilings; fixed-point saturation automatically formats to the maximum sentinel `2147483648.00 pg/mL [capped]`; stored dose unchanged when representable |

## OQ-01 — 0.0.1 scope (resolved 2026-12-31)

0.0.1 is the "quick pass" core: profile, doses, three forecasts, automatic
numeric saturation, plaintext storage, and docs. The `key init` modes, own
AES+RSA crypto, GnuPG/OpenSSL adapters, journal, and labs/fit start in
0.0.2–0.0.4. `hrt issue` was added to 0.0.1 at the user's request; it prints
the GitHub issue URL without opening a browser or accessing the network.

## OQ-02 — Dose ceilings and sublingual hold (resolved 2026-12-31)

The user removed the per-drug dose ceilings: there is no 100000 mg or
10000000 mg model input limit. Very large values are formatted automatically
through fixed-point saturation; the output sentinel and `[capped]` flag make
this visible. The 60-minute sublingual hold requirement remains and must be
disclosed in the evidence document even if source studies used shorter hold
times. Stored doses remain 64-bit integer micrograms; a value beyond that
storage bound is rejected as out of range rather than silently changed.

## OQ-03 — Gel measurement (resolved 2026-12-31 with evidence)

The note "一卡尺作为标准似乎是25g" is inconsistent with the literature. A
0.06% w/w estradiol gel contains 0.6 mg estradiol per gram: 1.25 g gel delivers
0.75 mg estradiol and 2.5 g delivers 1.5 mg. Archer et al. (PMID 14627859)
used 1.25–2.5 g daily and suggested starting at 1.25 g and increasing to 2.5 g
if needed; Brennan et al. (PMID 11294513) measured dose-proportional median
steady-state estradiol at these applications; Walters et al. (PMID 9651909)
describes 2.5 g Oestrogel over 720 cm² as a recommended dose; Taechakraichana
et al. (PMID 10087717) used 2.5 g gel (1.5 mg estradiol) daily. Thus a standard
measured application is likely 2.5 g gel = 1.5 mg estradiol (one "caliper" is
not 25 g or 25 mg; 25 g is a common tube size). These are postmenopausal,
mostly cisgender studies, not transgender-specific evidence. The app still
requires per-product concentration and ruler/pump conversion, and a gel model
must pass the normal evidence gate in 0.0.5.

## OQ-04 — Covariates

Age, weight, and height can influence PK, but the effect is drug- and
population-specific and often small relative to between-person variability.
Resolved 2026-12-31: age, height, and weight are stored only; no covariate is
applied unless a cited model supplies an equation. Generic allometric or BMI
adjustments are not added without evidence. Updated 2027-01-01: the opt-in
fixed-point PK/PD overlay (`hrt forecast --pd`) uses only explicitly cited
relationships: the Khairullah 2014 age baseline testosterone curve
(PMID 25268961), gonadectomy adrenal floor, E2-mediated HPG suppression, and
dynamic SHBG/free-hormone equations from the approved design, documented in
`docs/pk/pkpd.md` and `docs/pk/age_testosterone.md`. Height and weight still do
not alter 0.0.x concentration curves; no generic allometric/BMI adjustment is
applied.

## OQ-05 — Own crypto boundary (resolved 2026-12-31)

The owned mode is a hybrid: AES-256-GCM for the payload, RSA-4096-OAEP-SHA-256
for key wrapping, and owned SHA-256/512, HMAC, and PBKDF2 for hashing, integrity,
and password derivation. All of these are implemented in the owned C11 library;
no external crypto library is linked. Separately, option 4 delegates to the
system OpenSSL CLI and option 3 to the system GnuPG CLI (see
`data-and-crypto.md`). OpenSSL's `enc` command has no authenticated mode, so
the OpenSSL backend must use an authenticated CMS construction and probe for
support at runtime, failing closed when unavailable.

## OQ-06 — Duress password (resolved 2026-12-31)

The user rejected the decoy-vault design. A configured duress password triggers
immediate destruction of the hrt vault store: overwrite every known vault file
in place with OS CSPRNG bytes, flush, truncate, and unlink; if overwrite is
impossible, fall back to truncate/unlink ("quick format"). This is destructive
by design, not plausible deniability. No files outside the hrt vault store are
touched, and the limit that SSD wear levelling, copy-on-write filesystems,
snapshots, backups, and swap may retain copies must be documented. The exact
password-handling and supported-mode scope are specified in
`data-and-crypto.md`.

## OQ-07 — GnuPG key source in mode 3 (resolved 2026-12-31)

Mode 3 selects an existing PQC-capable recipient key by fingerprint. `key
init` validates the fingerprint by trial encryption with
`--require-pqc-encryption` and fails closed when the key is missing, revoked,
or not PQC-capable. hrt does not silently create or manage GnuPG keys. The
GnuPG passphrase stays in gpg-agent/pinentry, so hrt's duress wipe is not
offered in this mode.

## OQ-08 — Entropy interaction (resolved 2026-12-31, deferred)

0.0.2 uses the OS CSPRNG plus PBKDF2 password derivation only. Interactive
entropy gathering (keyboard/mouse timing, puzzles, or factorisation tasks) is
deferred to a later design. If added, it must be supplemental, must never
replace the OS CSPRNG, and must not claim that a deterministic puzzle is a
secret random source.

## OQ-09 — Lab calibration (resolved 2026-12-31)

Model-based individualisation from sparse labs is statistically delicate.
The 0.0.3 design resolves this with two explicit bounded methods selected by
the user: `exposure` (one concentration multiplier) and `exposure-ke`
(concentration and elimination-rate multipliers). Both use hard bounds,
stated log2 priors, a fixed-point grid, minimum usable-lab and
distinct-time rules, and a 90% marginal-interval width limit; unidentifiable
or sparse data are refused and shown with the population curve and
measurements only. Calibration is read-only, always shows prior/calibrated
curves, measurements, intervals, and data quality, and gives no dose advice.
Details are in [`../../pk/calibration.md`](../../pk/calibration.md) and
[`../superpowers/specs/2026-12-31-labs-calibration-design.md`](../superpowers/specs/2026-12-31-labs-calibration-design.md).
A fuller multi-parameter fit, if wanted, needs its own design and evidence
review.

## OQ-10 — Anti-androgen forecast scope (resolved 2027-01-01)

Spironolactone, bicalutamide, cyproterone acetate, and GnRH agonists are
listed under anti-androgens, but their therapeutic effect is not a single
simple concentration to forecast, and the app has no defensible concentration
model for them in 0.0.5. They are tracked-only entries with an explicit reason
and evidence note; `hrt forecast` skips them and prints a disclosure note. No
T-suppression or concentration curve is fabricated. Later PK/PD work and
latent inference require the approved design
[`../superpowers/specs/2027-01-01-journal-catalog-pkpd-inference-design.md`](../superpowers/specs/2027-01-01-journal-catalog-pkpd-inference-design.md)
and its own evidence/plans. Tracked-only entries are acceptable unless and
until a defensible model is approved.

## OQ-11 — Issue threshold

"接收5Issues后进入RC版本" can mean five issues received, five triaged, or
five fixed. The roadmap currently says five user issues received and triaged,
then RC branch work begins. Confirm the wording before public release.

## OQ-12 — Very large value presentation (resolved 2026-12-31)

There is no artificial per-drug/model input ceiling. When a forecast exceeds
the fixed-point or `PgMl` representation, it automatically saturates to
`2147483648.00 pg/mL [capped]`; the stored dose is unchanged when representable.
Negative or malformed input is still rejected, and no clamp is silent. Values
above the 64-bit microgram storage bound are rejected as out of range rather
than silently rewritten.
