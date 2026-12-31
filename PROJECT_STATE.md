# Project Continuity State

> Canonical navigation and current-state index for this repository's three coordinated projects. Update this file at the end of each work session. Detailed technical contracts remain in the project documents linked below.

## Repository identity

- Repository: `Apr1987/-ats-mini-amir-edition`
- Integration branch observed at bootstrap: `amir-boot-hub`
- This continuity system is introduced on the isolated branch: `project-continuity`
- Bootstrap source commit: `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`
- Do not assume the default `main` branch is the integration baseline. The previously observed comparison showed substantial divergence; never merge, reset, rebase, or retarget project branches as part of routine continuity updates.

## Projects and source-of-truth documents

| Project | Primary document | Code / workflow |
|---|---|---|
| AMIR EDITION | [AMIR_EDITION.md](AMIR_EDITION.md) | `ats-mini/`; `.github/workflows/build.yml` |
| AMIR BOOT HUB | [AMIR_BOOT_HUB.md](AMIR_BOOT_HUB.md) | `firmware/boot-hub/`; `.github/workflows/boot-hub-ci.yml` |
| AMIR RADIO RESCUE | [BOOT_HUB_TOOLS.md](BOOT_HUB_TOOLS.md) and RADIO RESCUE sections in AMIR_BOOT_HUB.md | `tools/boot-hub/`; `.github/workflows/build-radio-rescue-windows.yml` |

Project documents are authoritative for architecture, constraints, and release gates. This file is the concise index and session-level status, not a replacement for them.

## Current verified baseline

- The integration branch contained all three project areas at bootstrap.
- Bootstrap commit was `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`; the current verified integration-branch HEAD after merging PR #12 is `b87ba04996df5ea7b5964886243b4d11300e1293`.
- Existing CI runs observed on that exact commit:
  - AMIR BOOT HUB CI: successful.
  - AMIR RADIO RESCUE Windows: successful.
  - AMIR BOOT HUB Backup GUI Windows: successful.
  - Lint: successful.
- These are repository/CI results only. They do not establish physical-device acceptance.
- The AMIR EDITION build had a previously recorded successful CI run, but it was not represented as a new hardware test.
- No firmware compilation, flashing, erase, partition migration, eFuse operation, or hardware modification was performed to establish this baseline.

## Branch divergence review (2026-12-31)

A read-only comparison of `main` and `amir-boot-hub` confirmed they diverged from common ancestor `a8c3fda0dded4b0460c343e43f5d277c48db1611`: `main` has 5 unique commits and `amir-boot-hub` has 943 unique commits at the time checked.

The five commits unique to `main` were reviewed individually:
- `2ad8328` catalog trust-model documentation: superseded by a substantially expanded, more current trust-model document on `amir-boot-hub`.
- `6237803` catalog-validator formatting: the integration branch has a later validator with additional defensive input and sequence checks.
- `3907b5a` partition image-storage build integration: the integration branch CMake already includes the image-storage backend and additional runtime components.
- `6aff5e9` extent-allocator host-test integration: the integration branch host-test build already includes the allocator and further test targets.
- `70f318f` pending power-action cancellation fix: the integration branch already clears the pending action on cancellation and has additional cancellation handling.

Decision: do not cherry-pick or merge these five commits. The integration branch contains equivalent or evolved work, and importing the older commits risks conflicts or regression. This is a reviewed divergence, not a resolved branch relationship. Keep `main` and `amir-boot-hub` separate until the owner explicitly chooses a branch strategy.

## Project status snapshot

### AMIR EDITION
- Source implementation includes Smart Spectrum peak detection/waterfall, cooperative Smart Scanner, Reception History, DX/schedule correlation, Smart Antenna Assistant, bilingual Learning Mode, and localization work.
- Several acceptance items remain explicitly marked incomplete in [AMIR_EDITION.md](AMIR_EDITION.md), especially physical LCD, RF, persistence, and antenna workflow validation.
- Never convert source implementation into a claim of device-verified behavior without evidence.

### AMIR BOOT HUB
- Native ESP-IDF application and host-side validation are in development.
- The active receiver partition table remains the existing 8 MiB layout. Physical 16 MiB flash capacity does not authorize repartitioning or repurposing the upper half.
- Direct execution remains disabled/prototype-only. Production trust, key provisioning, recovery and hardware gates remain blockers.
- See [AMIR_BOOT_HUB.md](AMIR_BOOT_HUB.md).

### AMIR RADIO RESCUE
- Windows host tools and CI packaging/host regression checks exist.
- Full-flash restore and recovery capability are not physically validated on ATS Mini V4.
- A successful CI package is not proof of safe physical recovery.
- See [BOOT_HUB_TOOLS.md](BOOT_HUB_TOOLS.md).

## Non-negotiable operating constraints

1. Read `AGENTS.md` and relevant project documentation before changing code.
2. Do not compile firmware unless the owner explicitly asks.
3. Do not create new unit tests unless explicitly asked.
4. Never flash, erase, repartition, write eFuses, or modify hardware without explicit authorization for that operation.
5. Preserve existing project branches and reuse existing code/components before adding parallel implementations.
6. Keep changes scoped; avoid unrelated formatting, dependency changes, and documentation duplication.
7. Distinguish source-present, CI-validated, and hardware-validated states.
8. Record evidence as exact commit SHA plus workflow/run URL or reproducible hardware report. Never write “tested” without naming what was tested.
9. If branch relationships are unclear, stop and inspect. Never resolve divergence by guessing.

## Session protocol

At session start:
- Read this file, `TASKS.md`, and `SESSION_HANDOFF.md`.
- Verify the current branch and HEAD SHA in GitHub.
- Compare the live repository against the recorded baseline; report drift rather than silently overwriting it.
- Select one bounded task from `TASKS.md`.

At session end:
- Update task status and this snapshot only when supported by actual work/evidence.
- Write a concise handoff: completed, changed files/commit, checks actually run, remaining blocker, and exact next action.
- Link the exact commit and CI run where available.

## Last continuity update

- Date: 2026-12-31
- Change: continuity bootstrap, read-only branch-divergence review, and merge of PR #12 into `amir-boot-hub`.
- Current integration HEAD: `b87ba04996df5ea7b5964886243b4d11300e1293`.
- Merge evidence: [PR #12](https://github.com/Apr1987/-ats-mini-amir-edition/pull/12) and [merge commit](https://github.com/Apr1987/-ats-mini-amir-edition/commit/b87ba04996df5ea7b5964886243b4d11300e1293).
- The continuity branch checks passed before merge. No firmware compilation, hardware access, flashing, erase, partition changes, or eFuse operations occurred.
