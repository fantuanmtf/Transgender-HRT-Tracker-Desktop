# Roadmap

Versions are 0.0.x milestones. Each milestone must be usable and tested on
its own; features are not merged half-built behind hidden flags. 0.0.1 is the
core CLI slice. 0.0.9 is the feature-complete English CLI offered for open
use. The Qt desktop is a later track and is not a 0.0.x deliverable.

## 0.0.1 — Core CLI slice

**Goal:** prove the architecture end to end with a small, honest, usable CLI.

**In scope**

- Header-only `include/hrt/` skeleton, `hrt` binary, CMake presets, own test
  harness, Linux tests, Windows cross-compilation target.
- Fixed-point Q32.32 arithmetic, exact decimal parsing, `PgMl` integer-hundredth
  formatting with `[capped]`, UTC time and duration parsing.
- Profile (direction, age, height, weight), dose records, bounded repeating
  schedule expansion.
- Plaintext schema-1 vault (`profile` + `doses`), atomic save, OS default path.
- Forecast for:
  - oral estradiol,
  - sublingual estradiol with the 60-minute-hold requirement,
  - testosterone cypionate intramuscular.
- Evidence and algorithm documents for those three models.
- CLI: `version`, `init`, `profile show`, `drugs`, `drug show`, `dose
  add/list/remove`, `forecast`, `issue` (prints the GitHub issues URL).
- Harm-reduction disclaimer in forecast output and README.

**Out of scope:** encryption/key init, journal, labs/calibration, GnuPG,
other drugs, guide content, Qt, translations.

**Exit criteria:** all tests in `plans/0.0.1.md` pass on Linux, sanitizer run
is clean, the Windows preset cross-compiles `hrt.exe`, and the three evidence
documents contain verified PMID/DOI-linked parameters. There is no per-drug
dose ceiling; automatic numeric saturation and maximum-sentinel formatting are
demonstrated by tests and by a manual CLI session.

## 0.0.2 — Private vault and `hrt key init`

**Goal:** the storage modes exist and the vault protects all user data.

- Vault envelope and mode detection; 0.0.1 plaintext vaults migrate through an
  explicit re-encrypt flow.
- `hrt key init` with four choices: own AES+RSA hybrid, plaintext, GnuPG PQC,
  and OpenSSL; explicit warning for plaintext; fail-closed behaviour for GnuPG
  and OpenSSL.
- Owned C11 crypto library: big-integer modules, RSA-4096-OAEP, SHA-256/512,
  HMAC, PBKDF2, AES-256-GCM, OS CSPRNG, wipe helpers, known-answer and
  negative tests.
- Password entry, memory locking/zeroisation, atomic sealed writes.
- Destructive duress password wipe for modes where hrt handles the password:
  CSPRNG overwrite of the vault store, with truncate/unlink fallback; no decoy
  vault, documented forensic limits.
- GnuPG adapter with capability probing, recipient selection/creation per
  OQ-07, private temp handling, and clear errors.
- OpenSSL adapter using authenticated CMS AES-256-GCM, runtime capability
  probe, private temp handling, and no fallback to unauthenticated `enc`.

**Exit criteria:** round-trip for each mode on Linux; wrong password/tampered
ciphertext fail closed; GnuPG absent or non-PQC fails with a specific message;
OpenSSL without CMS AES-GCM fails closed; a duress test proves wipe and
unlink/truncate fallback on a temporary vault; memory/secret logging review;
Windows cross-compile still clean.

## 0.0.3 — Labs and bounded calibration

- Lab entry: analyte, value, unit, collection time, relevant dose context;
  exact unit conversion (for example testosterone ng/dL to pg/mL ×10).
- Forecast overlay of measured points.
- Bounded calibration of a small number of individual factors with a prior,
  identifiability checks, and refusal when data are insufficient; fixed-point
  optimiser design and tests.
- Calibration never changes doses, never gives dosing advice, and always shows
  prior vs calibrated curves and uncertainty.
- Guide content for lab interpretation belongs to 0.0.6; 0.0.3 provides data
  and visuals only.

**Exit criteria:** dedicated design approved (including the algorithm and
parameterisation), synthetic recovery tests, refusal tests for sparse data,
and no-advice tests.

## 0.0.4 — Journal

- Timestamped text entries, list/show/edit/delete, included in the same vault
  and therefore under the selected encryption mode.
- Search is local and simple; no analytics.
- Length limits, escaping, and Unicode round-trip tests. English UI; content
  may be any UTF-8 text.

**Exit criteria:** journal survives every storage mode; encryption tests cover
journal text; migrated schema version tested.

## 0.0.5 — Broad drug catalog

- Implement the coverage map in `pk-model.md`: transfem anti-androgens,
  estrogens (oral, sublingual/buccal, gel, patch, injectable esters),
  progestogens; transmasc androgens (cypionate, enanthate, undecanoate, gels,
  patch, pellets) and adjuncts.
- Each entry is either forecast-capable (evidence document + parameters +
  tests) or explicitly tracked-only. No placeholder curves.
- Product-specific gel units with concentration and package/measurement
  conversion; OQ-03's literature finding (0.06% gel: 1.25 g = 0.75 mg,
  2.5 g = 1.5 mg estradiol; one measured application is not 25 g) is a
  starting point, but each gel still needs its own evidence document.
- Covariates applied only where a cited model provides the equation.

**Exit criteria:** catalog tests for unique ids, coverage, groups/classes,
evidence-doc links, and numeric saturation boundaries; per-drug
golden/property tests; docs reviewed.

## 0.0.6 — Embedded guides

- Write and embed English guides:
  - **OpSec**: device/file hygiene, threat model, backups, safer communication,
    what encryption does not protect against, daily learning checklist.
  - **Physiology**: commonly expected effects and timelines for feminising
    and masculinising therapy, and warning signs that need a clinician or
    urgent care; written without diagnosis or DIY instructions.
  - **Clinic guide**: the common hormone panel ("six hormones": FSH, LH,
    estradiol, progesterone, total testosterone, prolactin), why tests may be
    ordered, timing relative to doses, bone density (DXA) and when it may be
    indicated, and questions to ask. Do not promise every clinician orders
    every test.
- Guides are source text in `docs/guides/en/`, converted to generated headers
  under `include/hrt/guides/` by a tool; no runtime file dependency.
- CLI access (`hrt guide ...`); GUI later reuses the same data.
- Every guide includes sources, last-reviewed date, and the non-medical-advice
  notice; explicitly does not recommend DIY HRT.

**Exit criteria:** embedded content matches source via a generation check;
CLI renders every guide; sources verified; plain-language review.

## 0.0.7 — Hardening and packaging

- Fuzz parsers, JSON, schedule expansion, and the solver; ASan/UBSan runs.
- Extreme-value matrix tests for every model through numeric saturation (there
  is no per-drug dose ceiling).
- Windows runtime verification (runner or documented manual matrix), release
  artifacts, reproducible build instructions.
- Backup/export/import (plaintext export requires confirmation), restore
  tests, corruption detection tests, and mode migration tests.

**Exit criteria:** fuzz targets run clean for the agreed budget; ASan/UBSan
clean; Windows artifact built and smoke-tested; backup/restore drill passes.

## 0.0.8 — Polish and i18n readiness

- CLI help, error wording, table layout, and documentation polish.
- Extract user-facing strings behind message-key helpers without adding a
  translation runtime unless needed; keep English as the only shipped locale.
- Accessibility/terminal-width checks, empty states, and onboarding copy.
- Review every open question; close or defer explicitly.

**Exit criteria:** no known P0/P1 defects; docs complete; string extraction
compiles; 0.0.9 scope frozen.

## 0.0.9 — Feature-complete open use

- All 0.0.1–0.0.8 features complete in English: CLI, PK models for both
  regimen directions, labs + bounded calibration, journal, four storage modes
  (own AES+RSA, plaintext, GnuPG PQC, OpenSSL), destructive duress wipe,
  embedded guides, backups.
- Update README to describe supported scope, privacy, safety, and known
  limitations. Publish 0.0.9 as the first open-use build.

**Exit criteria:** release checklist and full verification pass; no
placeholder model data; known limitations disclosed.

## Public use → five issues → RC

Working interpretation (OQ-11 asks for confirmation):

1. Publish 0.0.9 for open use.
2. Collect user issues; once **five user-reported issues** have been received
   and triaged, cut the `rc` branch from the current main.
3. Fix the accepted issues on the `rc` branch, add regression tests, and do
   not add new features there. Release candidates are `1.0.0-rc.N`.
4. After RC verification and no open release blockers, release `1.0.0`.

If the five issues are triaged as mostly invalid or duplicates, the threshold
question must be settled by the maintainer rather than silently reinterpreted.

## Later track — Qt desktop

Starts only after the CLI core is stable (no earlier than the RC/1.0 period,
unless explicitly reprioritised). Qt code lives under `src/gui/`, links the
header-only library and `app` use cases, and introduces no new PK, storage, or
crypto logic. The GUI's `init` flow exposes the same own-AES+RSA,
plaintext, GnuPG PQC, and OpenSSL choices plus password handling and an
optional interactive entropy ceremony designed for 0.0.2+. Translation work
starts after the English CLI and GUI strings are stable.
