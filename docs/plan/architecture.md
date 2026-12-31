# Architecture

## Guiding constraints

- **C++20 for the core and CLI; C11 for the owned cryptography layer.** The
  cryptography layer begins in 0.0.2 and implements AES+RSA hybrid primitives
  plus backends for system GnuPG and OpenSSL. CMake enables both C and C++ from the
  first commit so the boundary does not need to be retrofitted.
- **Header-only reusable library.** Everything under `include/hrt/` uses `.h`
  headers and `inline`/`inline constexpr` definitions. There are no `.cpp`
  files in the library. The CLI and tests own their `.cpp` files.
- **No third-party runtime or test dependencies.** The test harness lives in
  `tests/support/test.h`. Qt is a later front-end, not a dependency of 0.0.x.
- **One responsibility per file.** In particular there is no `pk.h`, no
  `crypto.h`, and no single command file that contains the whole CLI.
- **Deterministic, fixed-point computation and output.** No `float`, `double`,
  or `long double` in library or CLI prediction/storage code, including parsing
  and formatting. Approved 0.1.0 exception: `include/hrt/infer/` may use `double`
  internally for inference equations; displayed model levels stay fixed-point.
- **Tests are part of every task.** TDD is the default; sanitizer and fuzz
  builds are added as the model and parsers grow.

## Target repository layout

The tree below is the destination through 0.0.9. Files marked with a version
are introduced later; 0.0.1 creates only the subset listed in
`plans/0.0.1.md`.

```text
include/hrt/
  version.h
  base/
    result.h                 # Result<T>, Status, ErrorCode, no exceptions for domain errors
    fp.h                     # Q32.32 fixed-point value and saturating arithmetic
    fp_exp.h                 # fixed-point exp with bounded domain
    decimal.h                # exact decimal parsing to scaled integers
    decimal_format.h         # integer-only scaled/fixed-point decimal formatting
    pgml.h                   # integer hundredths of pg/mL + capped flag + formatter
    time.h                   # Instant, Duration, UTC ISO-8601 parsing/formatting
  model/
    profile.h                # regimen direction, age, height, weight, gonadectomy, baseline T
    dose_event.h             # DoseEvent
    schedule.h               # bounded expansion of repeating doses
    lab_result.h             # LabResult, exact lab units, conversion and validation
    journal_entry.h          # 0.0.4+, journal entry validation and UTF-8 checks
  pk/
    params.h                 # BatemanParams, shared PK units
    bateman.h                # one-compartment first-order input/elimination
    analyte_predictor.h      # shared fixed-point analyte prediction and scale hooks
  drugs/
    common/
      analyte.h              # Analyte (estradiol, testosterone, prolactin, ...)
      route.h                # Route (oral, sublingual, intramuscular, ...)
      drug_spec.h            # DrugSpec descriptor, optional forecast model, units
      gel_dose.h             # 0.0.5+, exact gel grams <-> micrograms conversion
    transfem/
      antiandrogen/          # spironolactone.h, cyproterone_acetate.h, ...
      estrogen/              # estradiol_oral.h, estradiol_sublingual.h, ...
      progestogen/           # progesterone.h, ...
    transmasc/
      androgen/              # testosterone_cypionate_im.h, ...
      adjunct/               # ...
    catalog_tracked.h        # 0.0.5+, tracked-only descriptors with reasons and evidence
    catalog.h                # composition only: includes descriptors and lists pointers
  app/
    forecast.h               # time-grid forecast built on analyte_predictor
    lab_overlay.h            # E2/T lab overlay at exact collection times
    calibration.h            # read-only run_calibration pipeline/outcome
    calibration_methods.h    # six-method metadata (fixed plus inference)
    calibration_infer_detail.h # inference-method calibration bridge
    lab_csv.h                # 0.1.0 CSV lab import parser
    vault_service.h          # load/validate/mutate/save use cases (CLI and later GUI)
  pd/
    age_baseline.h           # Khairullah age-baseline fixed-point curve
    binding.h                # fixed-point free/bioavailable E2 and T binding
    dynamics.h               # HPG-axis suppression and dynamic SHBG turnover
    pd_forecast.h            # opt-in fixed-point PK/PD forecast builder
  infer/                    # 0.1.0+, double-precision inference equations only
                            # (full_bayes.h is one evaluator over the 500-line soft limit by design)
    constants.h matrix.h stats.h types.h optimize.h field.h
    predict.h checks.h report.h outcome_helpers.h run.h
    mipd.h ekf.h ou_kalman.h full_bayes.h
  fit/
    grid.h                   # log2 parameter grid and fixed-point factor conversion
    objective.h              # observation residuals, prior term, posterior weight
    posterior.h              # marginal summaries, discretised intervals
    method.h                 # calibration method and evaluator interfaces
    exposure.h               # exposure method evaluator
    exposure_ke.h            # exposure-ke method evaluator
    registry.h               # method metadata, bounds, priors, lookup
  store/
    json_value.h             # JSON value model (integers only; no number floats)
    json_parser.h            # strict parser split as it grows
    json_writer.h            # deterministic serializer
    vault.h                  # Vault in-memory document, schema version 4
    vault_codec.h            # strict schema 1/2/3/4 decode, schema 4 encode
    vault_path.h             # OS default location and --vault override
    vault_io.h               # atomic read/write, permissions
    sealed_store.h           # 0.0.2+ encryption envelope dispatch
  crypto/                    # 0.0.2+, C11, ABI-compatible headers
    bigint_*.h               # limbs, add, sub, mul, div/mod, exp, compare
    rsa_*.h                  # keygen, OAEP, raw/RSAES helpers as needed
    sha256.h, sha512.h       # hashes; SHA-512 supports PBKDF2/HMAC choices
    hmac.h, pbkdf2.h         # password KDF and integrity primitives
    aes_gcm.h                # AES-256-GCM payload AEAD for own mode
    rng_os.h                 # OS CSPRNG adapter
    wipe.h                   # destructive overwrite/truncate/unlink helper
    gpg_backend.h            # system GnuPG PQC adapter
    openssl_backend.h        # system OpenSSL CMS adapter (runtime-probed)
  journal/                   # 0.0.4+, journal entries
  guides/                    # 0.0.6+, generated byte arrays from docs/guides/en/

src/cli/
  main.cpp                   # global option parsing and dispatch only
  args.h / args.cpp          # argv helpers, no domain logic
  dispatch.h / dispatch.cpp  # command routing and usage
  exit_code.h
  commands/
    command_context.h        # vault path, streams, error reporting
    version.cpp
    init.cpp
    key.cpp
    profile.cpp
    drugs.cpp                # drugs and drug show
    dose.cpp
    lab.cpp
    forecast.cpp
    calibrate.cpp
    journal.cpp              # 0.0.4+
    issue.cpp
    guide.cpp                # 0.0.6+
  render/
    forecast_table.h / .cpp
    lab_table.h / .cpp
    lab_overlay_table.h / .cpp
    calibration_report.h / .cpp
    journal_table.h / .cpp   # 0.0.4+
    pd_table.h / .cpp        # opt-in PD table renderer
    text_format.h / .cpp
  io/
    cli_io.h / .cpp          # file/stdin/stdout plumbing only
    password.h / .cpp

src/gui/                     # Qt, later track; depends on include/hrt and app

tests/
  support/test.h             # own tiny test registry and assertion macros
  test_main.cpp
  unit/...                   # mirrors include/hrt responsibilities
  integration/...            # runs the built hrt binary on temporary vaults
  vectors/...                # fixed-point, RSA, known-answer test vectors
  fuzz/...                   # 0.0.7+ optional libFuzzer targets
docs/
  plan/                      # this directory
  pk/                        # one evidence + algorithm document per model
  guides/                    # source text for embedded user guides
cmake/
  toolchains/mingw-w64.cmake
```

## Layers and dependency direction

```text
base
  ↑
model          pk              store (codec, io)
  ↑             ↑                 ↑
drugs (uses base + pk)            |
  ↑                               |
app (uses base, model, pk, drugs, store)
  ↑
cli  (uses app and render helpers; never calls the solver directly)
```

Rules:

- `base` depends on nothing.
- `model` depends only on `base`.
- `pk` depends on `base` and `model`; it does not know drug names.
- Each drug header depends on `base`, `pk/params.h`, and `drugs/common`.
- `drugs/catalog.h` is the only file that includes all drug descriptors. It
  contains no equations and no per-drug numbers beyond wiring.
- `app` is the place where catalog, clamping, forecasting, and vault operations
  meet. The CLI calls `app` and storage; it never recomputes PK values.
- `store` does not include `cli` or `app`. It may depend on `model`; catalog
  membership is validated by `app`.
- The later Qt GUI depends on `include/hrt` and `app`, like the CLI, and has no
  separate business logic.
- `crypto` (0.0.2+) is C11 and has no C++ dependency. A thin C++ RAII adapter
  may live in `store/` or `app/`, not inside `crypto/`.

## Numeric policy

### Fixed-point core

- `hrt::Fp` is a signed Q32.32 value stored in `int64_t raw`, where
  `value = raw / 2^32`. Its representable range is about
  `[-2^31, 2^31)`, with resolution `2^-32`.
- Arithmetic is saturating:

  | Operation | Behaviour |
  |---|---|
  | add / subtract | clamp to `Fp::max()` / `Fp::min()` on overflow |
  | multiply / divide | 128-bit intermediate when available, saturate on overflow; division by zero yields saturated value and is never UB |
  | negate | saturate `Fp::min()` to `Fp::max()` |
  | conversions from integer or ratio | checked, saturating |

- `__int128` is available on the supported GCC/Clang/MinGW-w64 toolchains. A
  static assertion guards the assumption; supporting a compiler without a
  128-bit type is a separate portability task, not a silent fallback.
- `fp_exp(Fp x)`:
  - saturates to `Fp::max()` when `x` is large enough that the result cannot
    be represented;
  - returns zero for sufficiently negative `x`;
  - uses range reduction by `ln 2` and an integer polynomial with fixed
    constants, not the C library `exp`;
  - has known-answer tests against integer reference values.
- No floating point is used to derive constants. Constants such as `ln 2` are
  written as integer raw values with a comment giving the decimal
  approximation for review, and are tested through identities and bounds.

### Clinical units

- Doses are stored in micrograms (`µg`) as `int64_t`. CLI input in milligrams
  is parsed exactly from the decimal string; `0.5 mg` becomes `500 µg`. No
  binary floating point is involved.
- There is no per-drug dose ceiling. The 64-bit microgram storage bound is a
  representation limit, not a clinical or model ceiling; input beyond it is
  rejected as `out_of_range`. Evaluation saturates at the fixed-point boundary
  and renders the maximum sentinel with `[capped]`.
- Concentrations are stored/computed in `pg/mL` using `Fp` internally.
- Displayed values are `PgMl { int64_t hundredths; bool capped; }`, where
  `hundredths = round(value * 100)` computed with integer arithmetic.
- `format_pg_ml` formats from the integer only, always with exactly two
  fractional digits, and appends ` [capped]` when `capped` is true. It is
  locale-independent: the decimal separator is always `.`.
- The numeric ceiling of `PgMl` is `kMaxHundredths = 214748364800`, rendering
  as `2147483648.00 pg/mL [capped]`. This sentinel is used automatically when
  fixed-point arithmetic saturates during a forecast; no per-drug clamp is
  applied first.
- JSON stored by the app contains only integer numbers. The JSON parser
  rejects fractional or exponent number tokens; notes and journal text are
  JSON strings, not numbers.

### Rounding

- Dose parsing is exact at the input scale; a value that would require more
  precision than the declared scale is rejected unless the extra digits are
  zero.
- `PgMl` conversion rounds to nearest hundredth with half-up on non-negative
  values. Concentrations are non-negative; negative intermediate results are
  treated as zero with a cap/zero clamp reason in debug assertions.

## Time

- `Instant` is seconds since the Unix epoch, UTC, stored as `int64_t`.
- Supported ISO-8601 inputs are `YYYY-MM-DDTHH:MM:SSZ` and
  `YYYY-MM-DDTHH:MM:SS±HH:MM`; local times without an offset are rejected.
  Supported years are 1970 through 9999.
- Output timestamps are always UTC with a trailing `Z`.
- `Duration` is a positive integer with unit `s`, `m`, `h`, `d`, or `w`.
  Months and years are deliberately not durations in the model.
- No `mktime`, `localtime`, `timegm`, or timezone database is used for parsing
  and formatting; plans use the civil-date algorithm in 64-bit integer math.

## Error model

- Domain and I/O functions return `Result<T>` or `Status` with an `ErrorCode`
  (for example `invalid_argument`, `out_of_range`, `not_found`, `io_error`,
  `corrupt_data`, `unsupported`). Messages are short English strings suitable
  for CLI stderr.
- Exceptions are not used for validation or expected failure. Header-only code
  must not throw across the C crypto boundary.
- CLI exit codes: `0` success, `2` usage error, `3` data/validation error,
  `4` I/O error. An unexpected internal failure maps to `5` and prints a short
  message without a stack trace.

## File and decomposition rules

These rules exist to prevent a single oversized file from becoming the place
where every future change lands.

- One primary type or one cohesive concern per header. A drug/route gets its
  own header under `drugs/<population>/<class>/`.
- Soft limit: 400 physical lines per file. A file over 500 lines must be split
  before merging, or carry an explicit written exception in the task/PR
  explaining why splitting would mix responsibilities. Tests follow the same
  guideline unless a table-driven fixture is inherently large.
- `catalog.h` may contain only includes and wiring. A registry helper may be
  separated if wiring becomes non-trivial.
- CLI commands are separate translation units. `main.cpp` contains dispatch
  and global option handling only. Rendering lives in `render/`.
- No dead code or speculative "generic" abstractions. Shared pieces move to
  `common/` only when a second real user exists.
- Each model file maps to one evidence document path recorded in its
  `DrugSpec`.

## Build, platforms, and toolchain

- CMake (minimum version set in the plan) with presets for:
  - `linux-debug` (default developer loop),
  - `linux-release`,
  - `linux-asan-ubsan`,
  - `windows-mingw-release` using `cmake/toolchains/mingw-w64.cmake`.
- C++20, C11. Compiler warnings enabled (`-Wall -Wextra -Wpedantic
  -Wconversion`); warnings are fixed, not suppressed casually.
- Linux uses POSIX file APIs where needed; Windows uses Win32 APIs for
  atomic replacement, permissions, and secure memory. MinGW-w64 is the first
  cross-compilation target. No POSIX-only header may be included
  unconditionally in code compiled for Windows.
- Default vault locations:
  - Linux: `$XDG_DATA_HOME/hrt/vault.json`, otherwise
    `$HOME/.local/share/hrt/vault.json`.
  - Windows: `%LOCALAPPDATA%\hrt\vault.json`.
  - `--vault PATH` overrides the default for every command and tests.
- 0.0.1 storage is plaintext JSON. Sealed container formats arrive in 0.0.2;
  the vault document keeps its own schema version inside the envelope.

## Testing strategy

- Own harness (`tests/support/test.h`): a `TEST(name)` registration macro,
  `EXPECT_TRUE`, `EXPECT_EQ`, `EXPECT_NE`, and a runner that prints failing
  test names and returns non-zero. No external framework.
- Unit tests are split by module. Integration tests invoke the built `hrt`
  binary against a temporary vault directory. CLI integration tests run on
  POSIX in 0.0.1; Windows is verified by cross-compilation in 0.0.1 and by
  runtime tests when a Windows runner is added.
- Every bug fix adds a regression test. Property-style loops over extreme
  values are expected for numeric code.
- Sanitizers (ASan + UBSan) run the full test suite before each milestone;
  fuzz targets are added for parsers and the solver in 0.0.7 (or earlier if a
  parser is rewritten).
- Build output paths for integration tests are passed as compile definitions,
  not discovered by searching the filesystem from tests.

## Future front-end boundary

Qt is intentionally out of scope for 0.0.x. The boundary that makes it
possible later is `include/hrt/app`: the CLI and GUI both call use cases such
as "add doses", "compute forecast", "load vault", "save vault" and render the
returned structured values themselves. No Qt type may enter `include/hrt/`.
