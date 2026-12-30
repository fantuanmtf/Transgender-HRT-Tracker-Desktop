# Transgender HRT Tracker Desktop

`hrt` is a local-first, harm-reduction hormone tracker with a deterministic
pharmacokinetic (PK) model built from published medical literature. Version
0.0.1 is the first plaintext command-line core slice; the Qt desktop front end
and encrypted vaults come later.

**This software is not medical advice and is not a substitute for a clinician.**
The app never recommends a dose, never diagnoses, and never tells anyone to
start, stop, or change prescribed medication. With hormonal therapy, work with
a qualified clinician and discuss laboratory monitoring and bone health.

## What 0.0.1 includes

- A profile (`feminizing` or `masculinizing`, age, height, weight) stored for
  future use; 0.0.1 does not apply covariate adjustments.
- A small dose journal with one-off and bounded repeating entries.
- Deterministic forecasts for three routes only:
  - oral estradiol;
  - sublingual estradiol, with a documented 60-minute hold assumption;
  - intramuscular testosterone cypionate (dose recorded as the ester).
- Fixed-point integer arithmetic throughout; concentrations are always shown as
  `xxx.xx pg/mL`. There is no floating-point calculation.
- No per-drug dose ceiling. A stored dose is evaluated as recorded. If the
  fixed-point result exceeds its representable range, it is shown as
  `2147483648.00 pg/mL [capped]` so saturation is never silent.
- A plaintext JSON vault (schema 1) with only `profile` and `doses`, written
  atomically with owner-only permissions on POSIX.
- `hrt issue`, which prints the project's GitHub issue URL.

## What 0.0.1 does not include yet

There is **no encryption, no password or key setup, no duress-wipe feature,
no journal notes, no laboratory import or calibration, no GnuPG or OpenSSL
integration, no other drugs, no embedded guides, and no GUI or translations**
in 0.0.1. The 0.0.1 vault is **plaintext**: anyone who can read the file can
read the health data. Keep it on a trusted, access-controlled computer and do
not put it in cloud storage or version control.

## Build

Prerequisites:

- CMake 3.25 or newer;
- a C++20 compiler (GCC 11+ or Clang 14+);
- on Windows, an optional MinGW-w64 cross toolchain (`x86_64-w64-mingw32-g++`)
  for cross-compiling from Linux.

Linux debug build and tests:

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug --output-on-failure
```

Release and sanitizer builds:

```bash
cmake --preset linux-release && cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure

cmake --preset linux-asan-ubsan && cmake --build --preset linux-asan-ubsan
ctest --preset linux-asan-ubsan --output-on-failure
```

`tools/verify.sh` runs the three Linux verification cycles and stops on the
first failure.

Windows cross-compile from Linux (install `g++-mingw-w64-x86-64` first):

```bash
cmake --preset windows-mingw-release
cmake --build --preset windows-mingw-release
file build/windows-mingw-release/hrt.exe
```

The Windows build is also checked by `.github/workflows/ci.yml`.

## Quickstart (plaintext temporary vault)

```bash
cmake --build --preset linux-debug
alias hrt="$PWD/build/linux-debug/hrt"

hrt version
hrt --vault /tmp/hrt-demo.json init \
  --direction feminizing --age 28 --height-cm 170.0 --weight-kg 65.000
hrt --vault /tmp/hrt-demo.json profile show
hrt drugs
hrt drug show estradiol_sublingual
hrt --vault /tmp/hrt-demo.json dose add \
  --drug estradiol_oral --mg 2 --at 2026-01-01T00:00:00Z
hrt --vault /tmp/hrt-demo.json dose add \
  --drug estradiol_sublingual --mg 2 --at 2026-01-02T00:00:00Z
hrt --vault /tmp/hrt-demo.json dose list
hrt --vault /tmp/hrt-demo.json forecast \
  --from 2026-01-01T00:00:00Z --to 2026-01-03T00:00:00Z --step 12h
hrt --vault /tmp/hrt-demo.json dose remove 1
hrt issue
```

Without `--vault`, the default path is
`$XDG_DATA_HOME/hrt/vault.json` (or `$HOME/.local/share/hrt/vault.json`) on
POSIX and `%LOCALAPPDATA%\hrt\vault.json` on Windows. In 0.0.1 that file is
plaintext JSON and contains no decimal numbers.

Every forecast prints:

```text
Model estimate only. Not medical advice. Do not change your prescribed dose based on this output.
```

## Project documents

- [`docs/plan/product.md`](docs/plan/product.md) — scope, users, safety rules
- [`docs/plan/architecture.md`](docs/plan/architecture.md) — module boundaries and numeric policy
- [`docs/plan/pk-model.md`](docs/plan/pk-model.md) — PK equations, evidence rules, coverage plan
- [`docs/plan/data-and-crypto.md`](docs/plan/data-and-crypto.md) — vault schema and future encryption design
- [`docs/plan/roadmap.md`](docs/plan/roadmap.md) — 0.0.1 through 0.0.9, public issue gate, RC, and Qt track
- [`docs/plan/open-questions.md`](docs/plan/open-questions.md) — open and resolved decisions
- [`docs/pk/README.md`](docs/pk/README.md) — shared PK method and evidence-saturation rules
- [`docs/pk/estradiol_oral.md`](docs/pk/estradiol_oral.md), [`docs/pk/estradiol_sublingual.md`](docs/pk/estradiol_sublingual.md), [`docs/pk/testosterone_cypionate_im.md`](docs/pk/testosterone_cypionate_im.md) — cited parameter evidence

## Roadmap summary

0.0.1 is the plaintext core CLI. Later milestones add encrypted vaults with
the planned four-mode `key init` (owned AES+RSA hybrid, plaintext, system
GnuPG PQC, system OpenSSL CMS), destructive duress wipe, laboratory fitting,
journal entries, broader drug coverage, embedded physiology/OpSec/clinic
guides, and hardening through 0.0.9. After public 0.0.9 use and five triaged
issues, work moves to an RC branch; Qt is a later front-end track. See
[`docs/plan/roadmap.md`](docs/plan/roadmap.md).

## License

BSD-3-Clause; see [`LICENSE`](LICENSE).
