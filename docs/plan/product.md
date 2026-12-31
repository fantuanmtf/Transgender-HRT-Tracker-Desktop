# Product

## Intent

`hrt` is a local-first, private hormone therapy tracker for transgender people.
It starts as a command-line program and later grows a Qt desktop front-end on
the same header-only core. Its purpose is harm reduction: help a user keep an
accurate record of their own regimen and labs, understand the range a
pharmacokinetic (PK) model estimates for their recorded doses, and learn when
a symptom or result deserves medical attention.

The app is written for people who are already using, or are considering
discussing, hormone therapy with a clinician. It does not assume the user has
a supportive clinician, and it never pretends to replace one.

## Users and jobs

- **Transfeminine users** tracking estrogens, anti-androgens, progestogens,
  labs, and how a prescribed or self-managed regimen relates to modelled
  estradiol levels.
- **Transmasculine users** tracking androgens and adjuncts, labs, and modelled
  testosterone levels.
- **Non-binary users** may use either regimen direction. `direction` describes
  the regimen (feminising or masculinising), not the user's identity.
- **People preparing for an appointment** who want a clean history and
  questions to ask about lab panels, bone density, or symptoms.

The user's jobs, in order of importance:

1. Record what was taken, when, and at what dose, without the app rewriting it.
2. See an honest model estimate over time, including where it is uncertain or
   outside the model's evidence.
3. Record labs and see how they compare with the model, then optionally let a
   bounded calibration adjust the model.
4. Keep a private journal alongside the health record.
5. Read embedded, source-backed guidance on OpSec, expected and warning
   physiology, and what to ask for at a clinic.
6. Choose whether data at rest is plaintext, protected by the app's own
   AES+RSA hybrid mode, the system's GnuPG post-quantum mode, or the system's
   OpenSSL mode.

## Goals

- One self-contained header-only library under `include/hrt/` and one `hrt`
  CLI, building on Linux natively and for Windows via cross-compilation.
- Deterministic, fixed-point model and display path: output is always
  `xxx.xx pg/mL`, produced from integers.
- A PK model that covers both transfeminine and transmasculine regimens and is
  organised by population, drug class, and individual drug/route file.
- Stable behaviour for extreme inputs: no artificial dose ceiling; when a
  value exceeds the numeric representation it auto-formats to the maximum
  sentinel with `[capped]`, and never crashes, wraps around, or emits NaN/Inf.
- Evidence documents for every model, with PubMed identifiers, equations,
  parameter sources, domains, and limitations.
- A credible privacy story with three encrypted storage modes (own AES+RSA
  hybrid, system GnuPG PQC, system OpenSSL) plus plaintext, and an optional
  destructive duress password, without overclaiming what it protects against.
- Embedded user guides in English: OpSec, physiology (normal vs. see a
  clinician), and clinic navigation (hormone panel, bone density, what to ask).

## Non-goals

- Recommending doses, titrating regimens, or telling a user to start, stop,
  or change medication.
- Diagnosing a condition or interpreting a lab as "safe" or "normal".
- Replacing emergency care, a clinician, or a pharmacy.
- Providing instructions for obtaining or administering unapproved drugs.
- Implementing post-quantum cryptography ourselves; GnuPG PQC is delegated to
  the system GnuPG installation, and the OpenSSL mode delegates to the system
  OpenSSL CLI.
- Cloud accounts, sync, telemetry, analytics, or social features.
- Qt GUI, installer, or mobile clients in 0.0.x.
- Translations before the English product is complete. 0.0.8 may prepare
  string extraction, but 0.0.9 ships English.

## Safety and product rules

### Model output

- Every forecast screen and document calls the result a **model estimate**,
  not a measurement. Forecast output ends with the disclaimer:
  `Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.`
- Population models cannot predict an individual exactly. The UI and docs must
  not imply precision beyond the evidence. A single line is not a guarantee;
  wherever the evidence supports an uncertainty range, that range must be
  shown, and where it does not, the limitation must be stated.
- The model must not be tuned to make a user's lab look "good". Disagreement
  between model and measurement is displayed, not hidden.

### Large values and numeric saturation

The user asked for no artificial upper dose limit and for very large values to
be formatted automatically instead of failing. The app uses two separate
concepts:

1. **Evidence range** — the dose/route range covered by cited studies. Going
   beyond it sets a warning that the value is an extrapolation. It does not
   clamp the dose.
2. **Numeric saturation** — fixed-point saturation if a computed result or
   displayed concentration exceeds what the numeric type can hold. The value
   auto-formats to the maximum sentinel and is flagged.

Rules:

- There is no per-drug model input ceiling. Valid doses are evaluated as
  recorded, subject only to the 64-bit microgram storage bound.
- Invalid input (malformed number, negative dose, impossible date, or a value
  too large for 64-bit microgram storage) is rejected with an error; it is not
  silently rewritten.
- The user's requested dose is stored unchanged when representable. Saturation
  happens during evaluation or rendering, so data can be corrected later and no
  history is silently edited.
- Any saturation adds `[capped]` to the rendered value, for example
  `2147483648.00 pg/mL [capped]`. A JSON/export form includes the flag and
  reason. The evidence docs explain that beyond-range values are extrapolations,
  not dosing guidance.

### Labs and calibration

- Lab values are user-entered measurements; units and collection time are
  required for any calibration.
- Calibration is bounded and regularised. It must expose the prior curve, the
  calibrated curve, the measurements, and the uncertainty. It must refuse to
  calibrate when the data cannot identify the parameters, rather than producing
  a confident-looking curve from one point.
- A calibration never changes stored doses, never creates a dose suggestion,
  and never overwrites a lab value.

### Privacy and safety

- Fully offline at runtime: no telemetry, no update checks, and no network
  calls at all. Evidence, formulas, parameters, and guides needed at runtime
  are embedded locally. The only external processes are the user-selected
  local GnuPG or OpenSSL backends.
- Journal text is health data and is stored inside the same vault as doses and
  labs, so it receives the same encryption mode.
- The app cannot protect against malware, keyloggers, an unlocked session, or
  coercion once the vault is unlocked. The threat model is documented rather
  than marketing language.
- A duress password is a destructive wipe of the hrt vault store, not a decoy
  vault and not a remote wipe. It overwrites known vault files with CSPRNG
  bytes where possible and falls back to truncation/unlink; it cannot guarantee
  physical erasure on SSDs, copy-on-write filesystems, snapshots, or external
  backups. It must not be advertised as plausible deniability or as protection
  against forensic examination until the design in `data-and-crypto.md` is
  implemented and reviewed.

### Medical guidance content

- Embedded guides explain what is commonly expected, what warrants contacting
  a clinician, and what red flags need urgent care. They do not diagnose.
- Clinic guide covers the common hormone panel (often referred to as "six
  hormones": FSH, LH, estradiol, progesterone, total testosterone, prolactin),
  why each may be ordered, and that bone density (DXA) is a separate assessment
  offered when clinically indicated. It must not promise that every clinician
  orders the same tests.
- Every guide lists sources and a "last reviewed" date. Content is educational
  and written in plain English.
- The app explicitly does not recommend DIY HRT. It provides harm-reduction
  information for people who may already be self-managing and encourages
  clinical care.
