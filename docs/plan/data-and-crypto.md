# Data and Encryption

This document covers the vault document, the `hrt key init` modes, the owned
AES+RSA hybrid implementation, the destructive duress-wipe design, the system
GnuPG PQC and OpenSSL adapters, and the limits of each protection. The
cryptography layer is scheduled for 0.0.2 unless OQ-01 changes the 0.0.1 scope.

## Data model

One local vault is one user's record. Logical sections:

- `profile`: regimen direction, age, height, weight, gonadectomy context (`none`, `hysterectomy_only`, `gonadectomy`), and optional baseline testosterone (hundredths of pg/mL, 0 = unset).
- `doses`: requested dose events (drug id, dose in µg, UTC instant, id).
- `labs` (0.0.3+): analyte, value, unit, collection time (canonical unit and
  integer hundredths; dose context is derived from recorded doses rather than
  snapshotted). Prolactin, progesterone, LH, and FSH are recordable but are not
  fitted to the E2/T models. SHBG (`nmol/L`) and albumin (`g/dL`) are recordable in schema 4 as PD inputs/context, not fitted to PK curves.
- `journal` (0.0.4+): timestamped text entries.
- `settings`: display and model preferences.

The current document schema is version 4 (PD extension), which stores `profile`,
`doses`, `labs`, and `journal` as plaintext JSON:

```json
{
  "schema": 4,
  "profile": {
    "direction": "feminizing",
    "age_years": 28,
    "height_mm": 1700,
    "weight_g": 65000,
    "gonadectomy": "none",
    "baseline_testosterone_pg_ml": 0
  },
  "doses": [
    {
      "id": 1,
      "drug": "estradiol_oral",
      "dose_ug": 2000,
      "at": 1767225600
    }
  ],
  "labs": [
    {
      "id": 1,
      "analyte": "testosterone",
      "value_hundredths": 550000,
      "unit": "pg/mL",
      "at": 1768377600
    }
  ],
  "journal": [
    {
      "id": 1,
      "at": 1767268800,
      "text": "First note"
    }
  ]
}
```

Rules:

- The document has its own `schema` integer, independent of the file
  envelope. Unknown newer schema versions are rejected with a clear message.
  Schema 1 (0.0.1/0.0.2) contains only `schema`, `profile`, and `doses`; it is
  accepted with empty `labs` and `journal` arrays. Schema 2 (0.0.3) contains
  `schema`, `profile`, `doses`, and `labs` and is accepted with an empty
  journal. Schema 3 (0.0.4/0.0.5) adds `journal` with the old four-key profile.
  All three migrate on write: all new writes use schema 4.
- Schema 4 has exactly the root keys `schema`, `profile`, `doses`, `labs`, and
  `journal`; `labs` and `journal` are required arrays (possibly empty). The
  schema-4 profile has exactly `direction`, `age_years`, `height_mm`,
  `weight_g`, `gonadectomy`, and `baseline_testosterone_pg_ml`. Migrated older
  profiles fill gonadectomy `none` and baseline `0`. Each lab object has
  exactly `id`, `analyte`, `value_hundredths`, `unit`, and `at`; each journal
  object has exactly `id`, `at`, and `text`. Unknown keys, missing keys,
  non-integer numbers, duplicate lab/journal IDs, unknown analytes, and
  invalid analyte/unit pairings are rejected. Schemas 1-3 reject `shbg` and
  `albumin` labs as corrupt data; schema 4 accepts all eight analytes.
- Journal `text` must be non-empty valid UTF-8, contain no U+0000, and be at
  most 16384 bytes; it is stored exactly without Unicode normalization. IDs are
  positive and unique within the current vault (max existing ID + 1 on add; the
  highest removed ID becomes available again, matching dose/lab IDs). Journal
  entries are encrypted with the rest of the vault in every sealed mode.
- Lab `value_hundredths` is a non-negative integer count of hundredths of the
  canonical unit: `pg/mL` for estradiol and testosterone, `ng/mL` for
  progesterone and prolactin, `mIU/mL` for LH and FSH, `nmol/L` for SHBG, and
  `g/dL` for albumin. Input units are converted exactly to the canonical unit
  and canonical spelling (testosterone `ng/dL` ×10 `pg/mL`, `ng/mL` ×1000
  `pg/mL`; albumin `g/L` ×0.1 `g/dL` with non-representable precision
  rejected); non-zero excess fractional digits are rejected rather than rounded. The maximum stored value is
  `kPgMlSaturatedHundredths - 1` (214748364799).
- JSON numbers in the vault are integers only. Decimals and exponents in
  number tokens are rejected by the parser. User-visible text lives in JSON
  strings.
- `vault.json` is the plaintext form. Sealed forms use a binary envelope with
  a magic and version header and store the encrypted vault document inside,
  including labs. The envelope's `mode` is not trusted for security decisions;
  the key that successfully authenticates the payload decides what was opened.
- Writes are atomic: write a temporary sibling file, flush, replace the
  target, and on POSIX create it with mode `0600`. A failed save must leave
  the previous vault intact.
- Default locations are defined in `architecture.md`; `--vault PATH` always
  overrides. No real user vault is ever committed or used as a test fixture.
- A stored dose has no model ceiling. It is stored as signed 64-bit
  micrograms; values above that representation bound are rejected as input
  errors, not clamped. Forecast saturation happens in the model/rendering layer
  and marks `[capped]`.

## `hrt key init` (0.0.2)

Interactive setup for a new vault. The user chooses exactly one storage mode:

```text
$ hrt key init
Choose how this vault is protected:
  1) Encrypt with hrt's own AES+RSA hybrid (password required)
  2) Do not encrypt (plaintext on disk)
  3) Encrypt with the system GnuPG post-quantum mode (GnuPG required)
  4) Encrypt with the system OpenSSL mode (OpenSSL required)
>
```

- **1 — Own AES+RSA mode:** generate an RSA-4096 keypair, protect the private
  key with a password-derived key, ask for an optional duress password (see
  below), initialise the vault, and save it sealed.
- **2 — plaintext:** print a clear warning that anyone with file access can
  read doses, labs, and journal entries; require an explicit confirmation;
  then write the plaintext vault. No key material is created.
- **3 — GnuPG PQC mode:** verify that a usable `gpg` installation and a
  PQC-encryption-capable recipient key are available, then initialise a vault
  encrypted by that backend. If PQC support is unavailable, fail closed with
  the detected problem and upgrade/key-setup guidance. Never fall back to
  classical encryption or to another mode silently.
- **4 — OpenSSL mode:** verify that the installed `openssl` supports
  authenticated CMS AES-256-GCM encryption and decryption, then initialise a
  vault using an OpenSSL-managed certificate/private key. If support is
  missing, fail closed. Never fall back to bare `openssl enc`.

Initialisation must refuse to overwrite an existing sealed vault. Migrating
between modes (including switching from 0.0.1 plaintext to mode 1/3/4) is an
explicit change operation that decrypts into memory, writes a new sealed
vault to a temporary path, verifies it, and only then replaces the old file
after a backup is offered. It is not part of 0.0.1.

Key-management operations after 0.0.2 (unlock, change password, re-wrap,
export/backup) must each have their own command design. They are not folded
into `key init`.

## Own AES+RSA hybrid mode design

The user asked for an owned AES+RSA combination: RSA and AES are both part of
the app's own implementation, while the system GnuPG and OpenSSL backends are
additional modes. Pure bulk RSA is not used. RSA-4096-OAEP wraps a random
symmetric key, AES-256-GCM encrypts the vault, and password protection uses
PBKDF2.

### Envelope

```text
magic "HRTV" | envelope version | mode | RSA key id
             | RSA-OAEP-SHA-256 wrapped data-encryption key
             | AES-256-GCM nonce | ciphertext+tag of vault document
             | fixed-size password slots (real, optional duress, unused random)
```

- A random 256-bit data-encryption key (DEK) is generated from the OS CSPRNG
  for each sealed save. The DEK is wrapped with RSA-4096-OAEP-SHA-256 using the
  vault's public key.
- The vault document is encrypted with AES-256-GCM under the DEK with a fresh
  random 96-bit nonce and associated data covering the envelope header, so a
  mode/header swap fails authentication. A fresh DEK per save means nonce reuse
  under the same key does not occur.
- The private key is stored encrypted under a password-derived key (KEK).
  Passwords are stretched with PBKDF2-HMAC-SHA-256 using a random 32-byte salt
  and a stored iteration count (initial minimum 600,000). The real password
  slot authenticates the KEK/private-key unlock; unlocking unwraps the DEK and
  verifies the payload tag. Wrong password or modified ciphertext fails closed.
- Password slots use the same size and construction for real, duress, and
  unused entries; unused entries are filled with CSPRNG bytes. The duress slot
  only validates a wipe token and never contains a decoy payload.
- Key generation uses the OS CSPRNG. The RSA key size is fixed at 4096 bits;
  smaller legacy keys are rejected.

### Owned crypto library layout (C11, header-only)

No single `crypto.h`. Planned files under `include/hrt/crypto/`:

| File | Responsibility |
|---|---|
| `bigint_limbs.h` | fixed-size limb representation and comparisons |
| `bigint_add_sub.h` | addition, subtraction, saturation/overflow handling |
| `bigint_mul.h` | schoolbook multiplication with 32-bit limbs and 64-bit intermediates |
| `bigint_divmod.h` | division/modulo and reductions needed by modular exponentiation |
| `bigint_modexp.h` | square-and-multiply modular exponentiation with bounded loops |
| `rsa_key.h` | RSA-4096 key structure, validation, serialization |
| `rsa_keygen.h` | prime generation and key construction |
| `rsa_oaep.h` | OAEP-SHA-256 encoding and RSA transform |
| `sha256.h` | SHA-256 for OAEP, HMAC, and PBKDF2 |
| `sha512.h` | SHA-512 for OAEP/PBKDF2 choices and vectors |
| `hmac.h` | HMAC over SHA-256/SHA-512 |
| `pbkdf2.h` | PBKDF2-HMAC-SHA-256/512 password derivation |
| `aes_gcm.h` | AES-256-GCM authenticated encryption |
| `rng_os.h` | `getrandom`/`/dev/urandom` on Linux, `BCryptGenRandom` on Windows |
| `wipe.h` | best-effort overwrite, truncate, unlink, and directory sync helpers |
| `gpg_backend.h` | system GnuPG process adapter |
| `openssl_backend.h` | system OpenSSL CMS process adapter |

Rules:

- C11, no C++ types, no exceptions. Each header uses `static inline` functions
  and prefixed names (`hrt_sha256_*`, `hrt_rsa_*`, `hrt_aes_gcm_*`) or a single
  translation-unit implementation pattern with a documented macro. ODR/linkage
  is tested by including the headers from two translation units.
- All loops have fixed upper bounds derived from the modulus or block size; no
  attacker-controlled loop counts beyond public size checks.
- Big-integer arithmetic is written for correctness and reviewability first.
  Performance is acceptable because the payload is small and RSA operations
  happen on unlock/save, not per forecast row.
- Known-answer tests include NIST/RFC vectors for SHA, HMAC, PBKDF2, AES-GCM,
  and RSA-OAEP plus round-trip, corrupted-ciphertext, wrong-password, and
  boundary tests. Development may cross-check results against OpenSSL in tests;
  the own mode does not link OpenSSL.
- The implementation is not claimed to be constant-time or side-channel
  hardened until a dedicated review and timing tests say so. The at-rest
  threat model is a powered-off or unattended device, not a local timing
  attacker. This limitation is written in the user docs.
- The owned public-key algorithm is RSA; AES-256-GCM is the owned symmetric
  payload cipher, as the user requested. The app does not implement ECC or
  post-quantum cryptography itself. Modes 3 and 4 delegate to external tools.

## Owned primitives and dependency boundary

OQ-05 is resolved: implement SHA-256/SHA-512, HMAC, PBKDF2-HMAC, AES-256-GCM,
RSA-4096-OAEP, big-integer arithmetic, and the OS RNG/wipe helpers inside the
owned C11 library. No ChaCha20-Poly1305 is planned. This keeps the own mode
free of linked third-party crypto libraries; the audit surface includes the
symmetric/hash/KDF code, not only RSA. External GnuPG and OpenSSL modes are
separate process adapters, not link-time dependencies.

## Duress password (destructive wipe)

The user rejected the decoy-vault idea and chose a destructive wipe: a
configured duress password directly wipes the hrt database/store, using
random-number overwrite where possible and quick format (truncate/unlink) when
overwrite is not possible.

Semantics:

- **Scope:** the hrt vault store only: the primary vault file plus hrt-created
  sibling backups, temporary files, and key files belonging to that vault.
  Never format a disk or touch files outside the store. With `--vault PATH`,
  companion files are identified by the store's documented naming scheme, not
  by scanning unrelated directories.
- **Detection:** duress is available in modes where hrt itself receives the
  unlock password: the own AES+RSA mode and the password-protected OpenSSL
  mode. GnuPG mode is excluded because `gpg-agent`/pinentry handles the
  passphrase outside hrt. A duress password is configured during `key init`
  with confirmation; it is stored only as a verifier slot, never as plaintext.
- **On trigger:** do not decrypt or display vault data. Overwrite every
  in-scope regular file in place with CSPRNG bytes, flush and `fsync` (or
  `FlushFileBuffers` on Windows), truncate to zero, rename to a random name,
  unlink, and sync the containing directory. If overwrite is impossible due to
  permissions or filesystem errors, fall back to truncate then unlink (quick
  format). If both fail, report a non-sensitive failure rather than claiming
  success.
- **Result:** the vault is gone by design and cannot be recovered with the
  real password. The CLI returns an unlock-failure-style exit rather than
  opening the vault; it must never be reachable by an ordinary typo or the real
  password.
- **Limits that must be documented:** SSD wear levelling, copy-on-write
  filesystems, filesystem journaling, snapshots, backups, swap/hibernation,
  and cloud sync may retain copies. Random overwrite is best-effort, not a
  physical-erasure guarantee. This is not plausible deniability: wiping is
  visible, and an attacker who already copied the vault still has the copy.
  A forgotten duress password can be reset only by reinitialising the vault,
  which destroys or replaces its current data.

## OpenSSL mode (system backend)

User requirement: option 4 dispatches encryption to the system OpenSSL, which
the user must already have installed. The app does not bundle OpenSSL or claim
authenticated encryption if the installed tool cannot provide it.

Findings from the OpenSSL documentation (Context7, 2026-12-31):

- `openssl enc` does not support authenticated modes such as GCM/CCM and the
  documentation says this is not planned. It cannot provide integrity on its
  own.
- `openssl cms` supports AES-GCM as AuthEnvelopedData. The CLI can encrypt with
  `-encrypt -aes-256-gcm` using a recipient certificate and decrypt with
  `-decrypt` using the private key. CMS EncryptedData does not support AEAD.
- The backend must therefore use an authenticated CMS construction (AES-256-GCM
  AuthEnvelopedData) or fail closed. It must never silently downgrade to bare
  `openssl enc -aes-256-cbc` without authentication.

Backend contract:

- Locate `openssl` via `PATH` or an explicit path setting. Never invoke through
  a shell; use an argument vector and check exit status/stderr.
- Runtime capability probe: use a private temporary directory and a fixed tiny
  test payload to verify encrypt/decrypt with CMS AES-256-GCM and the chosen
  key format. Do not infer support from a version string alone. If the probe
  fails, report the missing capability and fail closed.
- `key init` either selects an existing RSA certificate/key pair or generates a
  dedicated pair with OpenSSL; the exact prompt flow is finalised in the 0.0.2
  plan. The private key must be passphrase-protected. The certificate/key
  fingerprint or path is recorded in the vault metadata.
- Passphrases go through stdin or a private file descriptor, never argv or the
  environment. Prefer pipes to temporary files; if temp files are unavoidable,
  use restrictive permissions, clean them on every path, and never write
  plaintext outside the private directory.
- Decryption authenticates before exposing plaintext; a failed tag, missing
  key, wrong passphrase, or unsupported OpenSSL version fails closed with an
  actionable error. No fallback to the own mode or GnuPG mode.
- Duress wipe is available when hrt receives the password for the key; if the
  passphrase is handled solely by an external prompt not visible to hrt, the
  duress feature is disabled and documented.

## GnuPG PQC mode (system backend)

User requirement: option 3 dispatches encryption to the system GnuPG, which
the user must already have installed. The app does not bundle GnuPG, generate
keys silently without an explicit design, or claim PQC if the installed
version cannot provide it.

Findings from the GnuPG documentation (Context7, 2026-12-31):

- GnuPG exposes `--require-pqc-encryption`, which forces quantum-resistant
  encryption and fails if any recipient key is not quantum-resistant; it also
  requires AES-256. The documentation describes Kyber/ML-KEM (768/1024) as
  always used in a composite scheme with a classical ECC algorithm.
- `--quick-gen-key ... pqc ...` (with batch/loopback passphrase options) can
  create a key with a quantum-resistant encryption subkey; the manual
  describes PQC key material as a hybrid composite key with a GNU extension.
- These features are present in newer GnuPG releases, not in every distribution
  default. The app therefore has to probe the installed tool at runtime.

Backend contract:

- Locate `gpg` via `PATH` or an explicit path setting. Never invoke through a
  shell; use an argument vector and check exit status/stderr.
- Capability probe: inspect version and attempt a non-destructive check that
  the required PQC options/key type are supported. Do not infer support from
  the version string alone if an operation can answer it.
- Recipient: a specific PQC-capable key fingerprint stored in the vault
  header. `key init` must either select an existing eligible key or create a
  dedicated one; the choice is OQ-07. No auto-selection of an arbitrary
  classical key.
- Encrypt: `gpg --batch --yes --require-pqc-encryption --recipient
  <fingerprint> --output <tmp> --encrypt <input>` (exact flags finalised in
  0.0.2 with tests). If the command fails because the key is not PQC-capable
  or GnuPG is too old, fail closed with an actionable message.
- Decrypt: `gpg --batch --decrypt`; passphrase handling stays with gpg-agent
  and the user's pinentry setup; the app does not capture or store the GnuPG
  passphrase, and therefore does not offer the hrt duress wipe in this mode.
- Temporary plaintext and ciphertext files live in a private temporary
  directory with restrictive permissions and are removed on success and
  failure. Prefer pipes if they can be implemented without shell metacharacter
  risk; otherwise tests must verify cleanup.
- If `gpg` is missing, lacks PQC support, or the recipient key is missing or
  revoked, report which condition failed. Never silently use classical RSA or
  the app's own AES+RSA mode.
- Recipient metadata is checked against the actual ciphertext key ids (primary
  or encryption subkey) and a mismatch fails closed. GnuPG mode does not add
  sender authenticity: anyone holding the recipient public key can encrypt a
  replacement vault whose recipient matches the stored fingerprint. Active
  tampering is therefore a documented limitation of this mode, not prevented
  by GnuPG alone; filesystem access controls and offline backups remain
  important.

## Entropy collection

The user mentioned interactive entropy gathering through activities such as
big-integer factorisation or puzzles. The security position:

- The cryptographic root of trust is the OS CSPRNG (`getrandom` on Linux,
  `BCryptGenRandom` on Windows). It is never replaced or seeded solely from
  user interaction.
- Keyboard/mouse timing, puzzle choices, or solving arithmetic can be mixed in
  as additional input, but they are low-bandwidth and may be observable. They
  do not turn a weak password into a strong key and do not make a deterministic
  puzzle a random source.
- A factorisation task is proof-of-work, not secret entropy. It may be used as
  a pacing/ceremony step if it improves the UX, but the security argument must
  not depend on it. Passwords are strengthened with the KDF and its work
  factor.
- Plan: in 0.0.2, start with OS CSPRNG plus an explicit password confirmation.
  Any interactive entropy ceremony is deferred to its own design once OQ-08 is
  answered, and its output is mixed into key derivation only as supplemental
  input with tests showing that removing it still leaves an OS-random key.

## Memory handling and operational security

- Password input is read from the controlling terminal with echo disabled
  (`termios` on POSIX, console mode on Windows), never from argv, environment
  variables, shell history, or a visible prompt.
- Derived keys, private-key material, DEKs, and plaintext buffers are held in
  memory for the minimum time needed. Buffers that hold secrets are wiped with
  a compiler-resistant zeroisation routine before free and on error paths.
- Where the OS permits, secret pages are locked with `mlock`/`VirtualLock` to
  reduce swap exposure, with failure handled gracefully and documented.
- Core dumps and crash reporting are not enabled by the app. The app cannot
  prevent OS-level swap or hibernation copies of unlocked memory; this is in
  the threat model.
- Process arguments, command lines, temporary filenames, and error messages
  never contain passwords, keys, decrypted vault content, or journal text.
- No secret logging. Debug builds that log sensitive values are not shipped.
- File permissions: vaults and temporary files are owner-only. Backups and
  exports inherit restrictive permissions and warn when written to removable
  or shared locations.

## Threat model summary

| Scenario | Plaintext | Own AES+RSA | GnuPG PQC | OpenSSL CMS |
|---|---|---|---|---|
| Device powered off / file copied | Readable | Protected if password is strong | Protected by GnuPG key | Protected if key/passphrase is strong |
| Wrong password / tampered file | N/A | Fails closed | GnuPG failure | Fails closed (AEAD tag) |
| Someone knows the real password | Readable | Real vault; duress password available | Real vault; no hrt duress | Real vault; duress available if hrt handles password |
| Malware or keylogger while unlocked | Exposed | Exposed | Exposed | Exposed |
| Lost password | N/A | Data lost | Data lost unless GnuPG key can recover it | Data lost unless key/passphrase can recover it |
| Future quantum adversary copying ciphertext | Readable | Not claimed post-quantum | PQC mode targets this | Not claimed post-quantum |
| Duress password entered | N/A | Best-effort wipe of vault store | Not offered | Best-effort wipe of vault store |

The duress wipe is a destructive local action, not plausible deniability or a
remote wipe. It cannot guarantee removal from SSD slack, copy-on-write
snapshots, filesystem journals, backups, or sync services; those limitations
must be shown in the user documentation before the feature ships.
