# hrt

`hrt` is a local-first hormone therapy tracking and pharmacokinetic (PK)
forecasting command-line tool for transfeminine and transmasculine users.

> **Medical disclaimer:** hrt is a harm-reduction and record-keeping tool, not
> a medical device or a prescribing guide. Model forecasts are estimates, not
> lab results. Do not start, stop, or change any medication based on this
> output; talk to a qualified clinician. The app never diagnoses, never
> recommends a dose, and does not recommend DIY HRT.

Every forecast ends with:
`Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.`

## What 0.0.4, 0.0.5, and 0.1.0 include

- A header-only C++20 core library under `include/hrt/` and a thin `hrt` CLI.
- Local plaintext storage and four `hrt key init` protection modes:
  1. **Own AES+RSA hybrid** — own C11 crypto: AES-256-GCM payload, RSA-4096-OAEP-SHA-256 key wrapping, SHA-256/512, HMAC, PBKDF2-HMAC-SHA-256 (600,000 iterations), OS CSPRNG, and secure wipe helpers. No external crypto library is linked in this mode.
  2. **Plaintext** — raw schema-4 JSON with an explicit warning and confirmation.
  3. **GnuPG PQC** — system `gpg` with an existing PQC-capable recipient key, forced through `--require-pqc-encryption`; fails closed if PQC is unavailable.
  4. **OpenSSL CMS** — system `openssl` authenticated CMS AES-256-GCM (`AuthEnvelopedData`), using a dedicated passphrase-protected RSA key and certificate stored in the vault metadata; runtime-probed and fail-closed.
- A destructive **duress password** for modes where `hrt` handles the password (modes 1 and 4). It wipes the hrt vault store instead of opening the vault. There is no decoy vault.
- Explicit migration between storage modes with confirmation, temporary write and verification, and a backup file.
- Profile (direction, age, height, weight, gonadectomy context, optional baseline testosterone), dose records, bounded repeating schedule expansion, and plaintext/sealed vaults using atomic saves with owner-only permissions. `hrt profile show` displays the fields and `hrt profile update` updates gonadectomy and/or baseline testosterone.
- Lab records in vault schema 4: analyte, exact canonical value in integer hundredths of `pg/mL` (estradiol/testosterone), `ng/mL` (progesterone/prolactin), `mIU/mL` (LH/FSH), `nmol/L` (SHBG), or `g/dL` (albumin), collection time, and unit. Testosterone `ng/dL` converts exactly as `pg/mL = ng/dL * 10`; `ng/mL` converts as `pg/mL = ng/mL * 1000`; albumin `g/L` converts exactly as `g/dL = g/L * 0.1` (non-representable precision rejected, never rounded). Schema-1/2/3 vaults migrate to schema 4 on the next save.
- Evidence-backed forecasts for oral estradiol, sublingual estradiol (60-minute hold workflow), and intramuscular testosterone cypionate, with sources in `docs/pk/`. `hrt forecast` overlays recorded estradiol/testosterone lab points at their exact collection times. Opt-in `hrt forecast --pd` adds fixed-point physiology: age-dependent Khairullah 2014 baseline testosterone, HPG-axis suppression, dynamic SHBG, gonadectomy floor, and free/bioavailable E2/T, with explicit extrapolation and population-model warnings. Standard `hrt forecast` stays exogenous-only and byte-identical when `--pd` is absent.
- Read-only calibration (`hrt calibrate`) with six explicit methods: fixed-point `exposure` (one exposure multiplier) and `exposure-ke` (exposure plus elimination-rate multiplier), plus bounded inference methods `hybrid-mipd`, `ekf`, `ou-kalman`, and `full-bayes`. The four inference methods accept optional `--pd` for physiology-aware fitting; `exposure`/`exposure-ke` reject `--pd`. Methods state bounds, priors, assumptions, refusal rules, and data quality; valid refusals still show the prior curve and measurements and exit 0. Full-bayes `--pd` testosterone may fit latent `rho`/`aa` with non-diagnostic/non-causal caveats. Calibration is read-only and never gives dose advice. See [`docs/pk/calibration.md`](docs/pk/calibration.md).
- Blood-test CSV import (`hrt lab import <file>`) with exact header `analyte,value,unit,at`, UTF-8/RFC4180 quoting, strict all-or-nothing validation with line-numbered errors, and a 10,000-row limit.
- Fixed-point Q32.32 prediction and display; `double` arithmetic is isolated to `include/hrt/infer/` for the four inference methods only. Displayed calibrated levels are still fixed-point predictions scaled by quantized factors/corrections. There is no per-drug dose ceiling; extreme values saturate and are visibly marked `[capped]`.
- Journal entries in vault schema 4 (introduced in schema 3): timestamped UTF-8 text (`journal add/list/show/edit/remove/search`) stored inside the same encrypted vault, with strict UTF-8/length validation and escaped previews. Schema-1/2 vaults migrate with an empty journal; profile defaults fill gonadectomy `none` and unset baseline.
- Broader catalog coverage in 0.0.5 with 28 unique entries: estrogens (oral, sublingual, 0.06% gel, patch, injectable esters), antiandrogens (spironolactone, cyproterone acetate, bicalutamide, GnRH agonists), progestogens, androgens (cypionate/enanthate/undecanoate, gels 1%/1.62%/2%, patch, pellets), and adjuncts. Only the three existing evidence-backed models produce concentration forecasts; every other entry is explicitly tracked-only with a recorded reason and its own evidence note in `docs/pk/`. `hrt forecast` skips tracked-only doses without failing and prints a disclosure note; it never fabricates a concentration or T-suppression curve. Gel products accept only `--gel-grams` with exact product-specific conversion to whole micrograms (0.06% gel: 1.25 g = 0.75 mg, 2.5 g = 1.5 mg; the 25 g tube is packaging, not a dose).
- CLI commands: `version`, `init`, `key init`, `key migrate`, `profile show/update`, `drugs`, `drug show`, `dose add/list/remove`, `lab add/list/remove/import`, `journal add/list/show/edit/remove/search`, `forecast`, `calibrate`, `issue`.

## Not included yet

There is no embedded guide content, interactive entropy
ceremony, password-change/re-wrap command, Qt GUI, or translation yet. GnuPG
mode does not create or manage keys and
does not offer the hrt duress wipe because the GnuPG passphrase is handled by
`gpg-agent`/pinentry. OpenSSL mode uses the system tool, not a linked library. On Windows, external
GnuPG/OpenSSL process adapters are compiled as unsupported stubs in 0.0.3; own
and plaintext modes are the tested path.

## Storage modes and operations

Choose a mode when creating a vault:

```sh
hrt --vault ./my.vault key init \
  --direction feminizing --age 28 --height-cm 170.0 --weight-kg 65.000
```

The command prints the four choices. Mode 1 and mode 4 prompt for a password
(no echo on a terminal), a confirmation, and an optional duress password.
Mode 2 prints a plaintext warning and requires typing `yes`. Mode 3 asks for
the fingerprint of an existing PQC-capable GnuPG recipient key. New vaults are
never created over an existing file.

Commands that read a sealed vault prompt for the password once per
invocation. Saves reuse the opened session and do not ask again. A wrong
password or damaged sealed vault fails closed with a non-sensitive error and
leaves the existing file unchanged. Default paths are
`$XDG_DATA_HOME/hrt/vault.json` (or `$HOME/.local/share/hrt/vault.json`) on
Linux and `%LOCALAPPDATA%\hrt\vault.json` on Windows; `--vault PATH` overrides
them.

### GnuPG PQC diagnostics

Mode 3 requires a `gpg` installation that supports PQC and an existing
PQC-capable recipient key. hrt validates the fingerprint by trial encryption
with `--require-pqc-encryption`; missing GnuPG, a missing/revoked recipient,
or a non-PQC key fails with a specific error. hrt does not silently generate
keys or fall back to classical or own encryption. GnuPG handles its own
passphrase and duress is not available in this mode. hrt checks that the
actual ciphertext recipient key ids belong to the stored fingerprint, but
GnuPG mode does not sign payloads with a separate user signing key: anyone who
has the recipient public key can encrypt a replacement vault. Active tampering
is therefore not prevented by GnuPG mode alone; protect filesystem access and
keep offline backups.

### OpenSSL CMS diagnostics

Mode 4 requires an `openssl` installation that can encrypt and decrypt CMS
AuthEnvelopedData with AES-256-GCM. The capability is probed at runtime; if it
fails, hrt refuses the operation. hrt never falls back to `openssl enc` or an
unauthenticated mode. Password material is passed to temporary files/tools
without using the shell or command-line arguments, and private temporary
directories are cleaned up on success and failure. The stored private key is
protected with PKCS#8 PBES2 (AES-256-CBC with 600,000 PBKDF2-HMAC-SHA-256
iterations), and the vault metadata and CMS ciphertext are authenticated with
a password-derived HMAC stored in the real password slot.

### Destructive duress password

In modes 1 and 4, entering the duress password triggers a best-effort wipe of
the hrt vault store: the primary vault file and hrt-created sibling temporary
and backup files are overwritten with CSPRNG bytes, flushed, truncated,
renamed, and unlinked. If overwrite is impossible, hrt falls back to
truncating and unlinking (quick format). If both fail, it reports a
non-sensitive failure rather than claiming success. No files outside the hrt
vault store are touched, and no whole disk is formatted.

This is destructive by design and **not plausible deniability**. Triggering it
does not open or display the vault, and it returns an unlock-style failure.
It is not a physical-erasure guarantee: SSD wear levelling, copy-on-write
filesystems, filesystem journaling, snapshots, backups, swap/hibernation, and
cloud sync may retain copies. An attacker who already copied the vault keeps
that copy. A lost password means the data cannot be recovered.

### Migrating a vault

Migration is explicit and never happens silently:

```sh
hrt --vault ./my.vault key migrate --to own
hrt --vault ./my.vault key migrate --to plaintext
hrt --vault ./my.vault key migrate --to gpg
hrt --vault ./my.vault key migrate --to openssl
```

The command opens the current vault, rejects migrating to its current mode,
collects the target password/duress or GnuPG fingerprint as needed, and asks
for exact `yes` confirmation. It writes a temporary sibling, re-opens and
verifies it, saves the previous vault as `<vault>.bak`, and only then replaces
the target. Plaintext migration prints a warning. Secrets are wiped from
short-lived buffers where possible; OS swap and hibernation are outside the
app's control.

## Build and test

Requires CMake >= 3.25 and a C++20/C11 compiler. No third-party runtime or test
libraries are linked in own mode; GnuPG and OpenSSL modes use externally
installed `gpg` and `openssl` executables.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug --output-on-failure

bash tools/verify.sh   # debug, release, ASan+UBSan
```

Windows cross-compilation uses the MinGW preset:

```sh
cmake --preset windows-mingw-release
cmake --build --preset windows-mingw-release
```

CI runs the Linux debug/release/sanitizer matrix and the MinGW cross-build.

## Quickstart

```sh
# Build first (see above), then use a temporary vault path for a try-out.
hrt --vault /tmp/hrt-demo.vault key init \
  --direction feminizing --age 28 --height-cm 170.0 --weight-kg 65.000
# Choose 2 for a disposable plaintext demo, or 1 for an encrypted vault.

hrt --vault /tmp/hrt-demo.vault profile show
# Optionally set physiology context (schema 4):
hrt --vault /tmp/hrt-demo.vault profile update \
  --gonadectomy none --baseline-testosterone 400.00 --unit pg/mL
hrt --vault /tmp/hrt-demo.vault drugs
hrt --vault /tmp/hrt-demo.vault drug show estradiol_sublingual
hrt --vault /tmp/hrt-demo.vault dose add \
  --drug estradiol_oral --mg 2 --at 2026-01-01T00:00:00Z
# Gel products use product-specific grams, never the tube package size:
hrt --vault /tmp/hrt-demo.vault dose add \
  --drug estradiol_gel_006 --gel-grams 1.25 --at 2026-01-02T00:00:00Z
hrt --vault /tmp/hrt-demo.vault dose list
hrt --vault /tmp/hrt-demo.vault journal add --text "First note" \
  --at 2026-01-01T12:00:00Z
hrt --vault /tmp/hrt-demo.vault journal list
hrt --vault /tmp/hrt-demo.vault lab add \
  --analyte estradiol --value 120.00 --unit pg/mL \
  --at 2026-01-01T06:00:00Z
hrt --vault /tmp/hrt-demo.vault lab list
hrt --vault /tmp/hrt-demo.vault forecast \
  --from 2026-01-01T00:00:00Z --to 2026-01-02T00:00:00Z --step 6h
# Opt-in fixed-point physiology (age baseline, SHBG, free/bioavailable hormones):
hrt --vault /tmp/hrt-demo.vault forecast --pd \
  --from 2026-01-01T00:00:00Z --to 2026-01-02T00:00:00Z --step 6h
hrt --vault /tmp/hrt-demo.vault lab import /tmp/labs.csv
hrt --vault /tmp/hrt-demo.vault calibrate \
  --analyte estradiol --method exposure \
  --from 2026-01-01T00:00:00Z --to 2026-01-02T00:00:00Z --step 6h
hrt --vault /tmp/hrt-demo.vault calibrate \
  --analyte testosterone --method hybrid-mipd --pd \
  --from 2026-01-01T00:00:00Z --to 2026-01-15T00:00:00Z --step 1d

# For encrypted modes (1, 3, or 4), enter the password when prompted.
```

`hrt calibrate` is read-only; it refuses sparse or unidentifiable data and
shows the population curve and measurements instead. Choose `--method
exposure`, `exposure-ke`, `hybrid-mipd`, `ekf`, `ou-kalman`, or `full-bayes`;
no method is selected implicitly. `--pd` is accepted by the four inference
methods and rejected by `exposure`/`exposure-ke`. Recorded labs also appear at
exact collection times in `hrt forecast` overlays. Schema-1/2/3 vaults are read
with schema-specific defaults and saved as schema 4 on the next save. Journal
entries and profile/lab fields live inside the same encrypted vault document
and survive every storage mode. `hrt forecast --pd` displays population PD
values and warnings; antiandrogen effects are not predicted by that forecast
(use a `--pd` inference calibration for a data-fitted latent `aa` factor,
which is non-causal and not a drug concentration).

`hrt issue` prints the GitHub issues URL:
`https://github.com/fantuanmtf/Transgender-HRT-Tracker-Desktop/issues`.

## Project documents

- [`docs/plan/product.md`](docs/plan/product.md) — scope, safety rules, non-goals.
- [`docs/plan/architecture.md`](docs/plan/architecture.md) — layout, layers, numeric policy.
- [`docs/plan/pk-model.md`](docs/plan/pk-model.md) — PK equations, evidence rules, drug coverage.
- [`docs/plan/data-and-crypto.md`](docs/plan/data-and-crypto.md) — vault modes, duress, threat model.
- [`docs/pk/`](docs/pk/README.md) — model evidence, parameters, PK/PD notes ([`pkpd.md`](docs/pk/pkpd.md), [`age_testosterone.md`](docs/pk/age_testosterone.md)), and calibration methods ([`calibration.md`](docs/pk/calibration.md)).
- [`docs/plan/roadmap.md`](docs/plan/roadmap.md) — milestones 0.0.1 through 0.0.9, public use, five-issue gate, RC branch, and later Qt track.
- [`docs/plan/open-questions.md`](docs/plan/open-questions.md) — decisions and remaining questions.
- [`docs/plan/plans/0.0.2.md`](docs/plan/plans/0.0.2.md) — 0.0.2 implementation plan.
- [`docs/plan/plans/0.0.3.md`](docs/plan/plans/0.0.3.md) — 0.0.3 implementation plan.
- [`docs/plan/plans/0.0.4-0.0.5.md`](docs/plan/plans/0.0.4-0.0.5.md) — 0.0.4 journal and 0.0.5 catalog implementation plan.
- [`docs/plan/plans/phase-b-pkpd.md`](docs/plan/plans/phase-b-pkpd.md) — fixed-point PK/PD modelling plan.
- [`docs/plan/plans/phase-c-inference.md`](docs/plan/plans/phase-c-inference.md) — CSV import and inference calibration plan.

0.0.3 completes labs and bounded calibration; 0.0.4 adds the journal; 0.0.5
adds the broad evidence-gated catalog; 0.1.0 adds schema-4 physiology, fixed-
point PK/PD (`forecast --pd`), CSV lab import, and the four inference
calibration methods. Later milestones add embedded guides, hardening, and
eventually the Qt desktop front-end. The app makes no network calls at runtime.

## License

BSD-3-Clause. See [`LICENSE`](LICENSE).
