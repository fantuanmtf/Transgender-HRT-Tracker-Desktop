# HRT Development Plans

This directory is the durable source of truth for the project across sessions.
It was started on 2026-12-31, when the repository contained only `README.md`
and the BSD-3-Clause `LICENSE`.

**Status:** 0.0.4 journal, 0.0.5 evidence-gated catalog, fixed-point PK/PD,
and 0.1.0 CSV import plus advanced calibration are implemented on branch
`0.0.4-0.0.5-modeling` (vault schema 4, journal, 28-entry catalog, opt-in
`forecast --pd`, six calibration methods). Later milestones remain planned;
unresolved decisions are tracked in [`open-questions.md`](open-questions.md).

## Reading order

1. [`product.md`](product.md) — why the project exists, who it serves, safety
   rules, and non-goals.
2. [`architecture.md`](architecture.md) — language, repository layout, module
   boundaries, numeric policy, build, and file-size rules.
3. [`pk-model.md`](pk-model.md) — pharmacokinetic modelling, evidence rules,
   drug coverage, lab fitting, numeric saturation, and gel evidence.
4. [`data-and-crypto.md`](data-and-crypto.md) — data schema, `hrt key init`
   modes, own AES+RSA design, destructive duress wipe, GnuPG PQC and OpenSSL
   adapters, and memory hygiene.
5. [`roadmap.md`](roadmap.md) — 0.0.1 through 0.0.9, public use, five-issue
   gate, RC branch, and the later Qt track.
6. [`open-questions.md`](open-questions.md) — decisions that are not settled.
7. [`plans/0.0.1.md`](plans/0.0.1.md) — task-by-task implementation plan for
   the first release.
8. [`plans/0.0.2.md`](plans/0.0.2.md) — task-by-task implementation plan for
   private vaults and key init.
9. [`plans/0.0.3.md`](plans/0.0.3.md) — task-by-task implementation plan for
   labs and bounded calibration.
10. [`plans/0.0.4-0.0.5.md`](plans/0.0.4-0.0.5.md) — Phase A journal and catalog plan.
10. [`plans/phase-b-pkpd.md`](plans/phase-b-pkpd.md) — fixed-point PK/PD
    overlay, schema 4, profile/lab extensions, and `forecast --pd`.
11. [`plans/phase-c-inference.md`](plans/phase-c-inference.md) — CSV import,
    inference methods, calibration integration, and version 0.1.0.

## Non-negotiable invariants

- Local-first, no telemetry, no network access in normal operation.
- Harm reduction, not DIY prescribing: the app never recommends a dose, never
  tells a user to stop or change prescribed medication, and never diagnoses.
- Every model output is labelled as a model estimate, not a lab result.
- There is no per-drug dose ceiling. A value that hits numeric saturation
  auto-formats to the maximum sentinel and is visibly marked `[capped]`; no
  clamp is silent.
- No PK parameter enters code without a cited evidence document under
  `docs/pk/`. Unsupported covariates are stored but not applied.
- No floating point in parsing, PK computation, storage, or rendering. All
  displayed concentrations are integer hundredths of `pg/mL`.
- The reusable library is header-only under `include/hrt/`, with `.h`
  headers. One responsibility per file; no `pk.h`-style god header and no
  god command file.
- English only through 0.0.9. Internationalisation comes later.
- No third-party runtime or test dependencies. Qt is a later, separate
  front-end track and is not part of 0.0.x.
- Encrypted data has no recovery backdoor. A lost password means lost data.
- The duress password performs a best-effort destructive wipe of the hrt vault
  store, not a decoy vault and not a remote or whole-disk wipe. Internal disk
  forensics limits are disclosed.

## Working agreement for future sessions

1. Read this file, `product.md`, `architecture.md`, the relevant plan, and
   `open-questions.md` before touching code.
2. Run `git status --short --branch` and `git --no-pager log --oneline -5`.
   Do not assume a previous session committed or finished its work.
3. Execute plans task by task. Before starting a task, confirm the previous
   task's tests pass. Do not widen scope inside a task; record new findings in
   `open-questions.md` and raise scope changes explicitly.
4. When a decision in `open-questions.md` is answered, update that entry with
   the decision, date, and any affected plan task. Keep documents consistent.
5. After each release milestone, update the status table below and record the
   verification commands and their results in the milestone notes.
6. Keep commits scoped to the task or document being changed. Never commit
   secrets, generated keys, real user health data, or local vault files.

## Status

| Milestone | State | Notes |
|---|---|---|
| Planning baseline | Draft for review | This directory |
| 0.0.1 core CLI slice | Complete 2026-12-31 | `tools/verify.sh` passed (debug, release, ASan/UBSan); MinGW cross-build produced `hrt.exe`; no floats scan clean; see [`plans/0.0.1.md`](plans/0.0.1.md) |
| 0.0.2 private vault and key init | Complete 2026-12-31 | Four storage modes, migration, duress wipe; Linux debug/release/ASan+UBSan and MinGW cross-build verified |
| 0.0.3 labs and calibration | Complete 2027-01-01 | Vault schema 2 labs, exact units, forecast overlay, read-only bounded calibration (`exposure`, `exposure-ke`), fixed-point grid and refusal checks; `tools/verify.sh` passed debug (521.71s), release (112.56s), ASan/UBSan (1489.42s); no-floats scan clean; see [`plans/0.0.3.md`](plans/0.0.3.md) |
| 0.0.4 journal | Complete 2027-01-01 | Vault schema 3/4 journal entries, CLI and sealed migration; verified with Phase A full debug ctest (783.68s) |
| 0.0.5 broad drug catalog | Complete 2027-01-01 | 28 entries (3 forecast, 25 tracked-only), exact gel dosing, evidence notes, forecast disclosure; verified with Phase A full debug ctest (783.68s) |
| 0.1.0 PK/PD + import + inference | Complete 2027-01-01 | Vault schema 4, Khairullah age baseline, HPG/SHBG/free-bioavailable PD (`forecast --pd`), CSV `lab import`, six explicit calibration methods including `hybrid-mipd`, `ekf`, `ou-kalman`, `full-bayes`; fixed-point prediction with double only in `include/hrt/infer/`; `tools/verify.sh` passed after final review fixes: debug (605.49s), release (151.94s), ASan/UBSan (1595.56s); no-floats/network source-policy scan clean outside `include/hrt/infer/` |
| 0.0.6 embedded guides | Provisional | OpSec, physiology, labs/bone density |
| 0.0.7 hardening and packaging | Provisional | |
| 0.0.8 polish and i18n readiness | Provisional | |
| 0.0.9 feature-complete open use | Provisional | English only |
| Public use → five issues → RC | Provisional | Threshold semantics in OQ-11 |
| Qt desktop | Later track | Starts only after the CLI core is stable |

## Document map

| File | Owns |
|---|---|
| `product.md` | Product scope, users, safety rules, non-goals |
| `architecture.md` | Code layout, layers, interfaces, numeric and file rules |
| `pk-model.md` | Model equations, evidence protocol, drug map, saturation, fitting |
| `data-and-crypto.md` | Vault schema, four storage modes, own AES+RSA, duress wipe, GnuPG/OpenSSL, threat model |
| `roadmap.md` | Milestone definitions and release gates |
| `open-questions.md` | Unresolved decisions with proposed defaults |
| `plans/0.0.1.md` | Granular TDD implementation plan for 0.0.1 |
| `plans/0.0.2.md` | Granular TDD implementation plan for 0.0.2 |
| `plans/0.0.3.md` | Granular TDD implementation plan for 0.0.3 |
| `plans/phase-b-pkpd.md` | Implementation plan for fixed-point PK/PD extensions |
| `plans/phase-c-inference.md` | Implementation plan for import and inference methods |
