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

## What 0.0.3 includes

- A header-only C++20 core library under `include/hrt/` and a thin `hrt` CLI.
- Local plaintext storage and four `hrt key init` protection modes:
  1. **Own AES+RSA hybrid** — own C11 crypto: AES-256-GCM payload, RSA-4096-OAEP-SHA-256 key wrapping, SHA-256/512, HMAC, PBKDF2-HMAC-SHA-256 (600,000 iterations), OS CSPRNG, and secure wipe helpers. No external crypto library is linked in this mode.
  2. **Plaintext** — raw schema-2 JSON with an explicit warning and confirmation.
  3. **GnuPG PQC** — system `gpg` with an existing PQC-capable recipient key, forced through `--require-pqc-encryption`; fails closed if PQC is unavailable.
  4. **OpenSSL CMS** — system `openssl` authenticated CMS AES-256-GCM (`AuthEnvelopedData`), using a dedicated passphrase-protected RSA key and certificate stored in the vault metadata; runtime-probed and fail-closed.
- A destructive **duress password** for modes where `hrt` handles the password (modes 1 and 4). It wipes the hrt vault store instead of opening the vault. There is no decoy vault.
- Explicit migration between storage modes with confirmation, temporary write and verification, and a backup file.
- Profile (direction, age, height, weight), dose records, bounded repeating schedule expansion, and plaintext/sealed vaults using atomic saves with owner-only permissions.
- Lab records in vault schema 2: analyte, exact canonical value in integer hundredths of `pg/mL` (estradiol/testosterone), `ng/mL` (progesterone/prolactin), or `mIU/mL` (LH/FSH), collection time, and unit. Testosterone `ng/dL` converts exactly as `pg/mL = ng/dL * 10`; `ng/mL` converts as `pg/mL = ng/mL * 1000`. Schema-1 vaults are read with empty labs and written as schema 2 on the next save.
- Evidence-backed forecasts for oral estradiol, sublingual estradiol (60-minute hold workflow), and intramuscular testosterone cypionate, with sources in `docs/pk/`. `hrt forecast` overlays recorded estradiol/testosterone lab points at their exact collection times.
- Bounded fixed-point calibration (`hrt calibrate`) with two selectable methods: `exposure` (one exposure multiplier) and `exposure-ke` (exposure plus elimination-rate multiplier). Both use stated bounds and log2-scale priors, refuse sparse or unidentifiable data, and always show the prior curve, measured points, and (when accepted) the calibrated curve, factor estimates, and 90% marginal intervals, plus a data-quality statement. Calibration is read-only and never gives dose advice. See [`docs/pk/calibration.md`](docs/pk/calibration.md).
- Fixed-point Q32.32 arithmetic and integer hundredths of `pg/mL`; no floating point. There is no per-drug dose ceiling; extreme values saturate and are visibly marked `[capped]`.
- CLI commands: `version`, `init`, `key init`, `key migrate`, `profile show`, `drugs`, `drug show`, `dose add/list/remove`, `lab add/list/remove`, `forecast`, `calibrate`, `issue`.

## Not included yet

There is no journal, broader drug catalog, embedded guide content,
interactive entropy ceremony, password-change/re-wrap command, Qt GUI, or
translation in 0.0.3. GnuPG mode does not create or manage keys and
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
hrt --vault /tmp/hrt-demo.vault drugs
hrt --vault /tmp/hrt-demo.vault drug show estradiol_sublingual
hrt --vault /tmp/hrt-demo.vault dose add \
  --drug estradiol_oral --mg 2 --at 2026-01-01T00:00:00Z
hrt --vault /tmp/hrt-demo.vault dose list
hrt --vault /tmp/hrt-demo.vault lab add \
  --analyte estradiol --value 120.00 --unit pg/mL \
  --at 2026-01-01T06:00:00Z
hrt --vault /tmp/hrt-demo.vault lab list
hrt --vault /tmp/hrt-demo.vault forecast \
  --from 2026-01-01T00:00:00Z --to 2026-01-02T00:00:00Z --step 6h
hrt --vault /tmp/hrt-demo.vault calibrate \
  --analyte estradiol --method exposure \
  --from 2026-01-01T00:00:00Z --to 2026-01-02T00:00:00Z --step 6h

# For encrypted modes (1, 3, or 4), enter the password when prompted.
```

`hrt calibrate` is read-only; it refuses sparse or unidentifiable data and
shows the population curve and measurements instead. Choose `--method
exposure` for one exposure multiplier or `--method exposure-ke` for exposure
and elimination-rate multipliers; neither is selected implicitly. Recorded
labs also appear at exact collection times in `hrt forecast` overlays.
Schema-1 vaults are read with no labs and saved as schema 2 on the next save.

`hrt issue` prints the GitHub issues URL:
`https://github.com/fantuanmtf/Transgender-HRT-Tracker-Desktop/issues`.

## Project documents

- [`docs/plan/product.md`](docs/plan/product.md) — scope, safety rules, non-goals.
- [`docs/plan/architecture.md`](docs/plan/architecture.md) — layout, layers, numeric policy.
- [`docs/plan/pk-model.md`](docs/plan/pk-model.md) — PK equations, evidence rules, drug coverage.
- [`docs/plan/data-and-crypto.md`](docs/plan/data-and-crypto.md) — vault modes, duress, threat model.
- [`docs/pk/`](docs/pk/README.md) — model evidence, parameters, and calibration methods ([`calibration.md`](docs/pk/calibration.md)).
- [`docs/plan/roadmap.md`](docs/plan/roadmap.md) — milestones 0.0.1 through 0.0.9, public use, five-issue gate, RC branch, and later Qt track.
- [`docs/plan/open-questions.md`](docs/plan/open-questions.md) — decisions and remaining questions.
- [`docs/plan/plans/0.0.2.md`](docs/plan/plans/0.0.2.md) — 0.0.2 implementation plan.
- [`docs/plan/plans/0.0.3.md`](docs/plan/plans/0.0.3.md) — 0.0.3 implementation plan.

0.0.3 completes labs and bounded calibration. Later milestones add journal,
broader drug coverage, embedded guides, hardening, and eventually the Qt
desktop front-end.

## License

BSD-3-Clause. See [`LICENSE`](LICENSE).
