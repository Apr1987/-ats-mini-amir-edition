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
- The latest observed integration-branch commit was `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`.
- Existing CI runs observed on that exact commit:
  - AMIR BOOT HUB CI: successful.
  - AMIR RADIO RESCUE Windows: successful.
  - AMIR BOOT HUB Backup GUI Windows: successful.
  - Lint: successful.
- These are repository/CI results only. They do not establish physical-device acceptance.
- The AMIR EDITION build had a previously recorded successful CI run, but it was not represented as a new hardware test.
- No firmware compilation, flashing, erase, partition migration, eFuse operation, or hardware modification was performed to establish this baseline.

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
- Change: initial continuity system bootstrap on isolated branch.
- Evidence: source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`; existing CI run links are recorded in [SESSION_HANDOFF.md](SESSION_HANDOFF.md).
- No project source code or hardware state changed.
