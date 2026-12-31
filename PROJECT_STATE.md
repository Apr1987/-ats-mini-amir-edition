# Project Continuity State

> Canonical index for the three coordinated projects. Update only from verified repository evidence.

## Repository identity

- Repository: `Apr1987/-ats-mini-amir-edition`
- Active integration branch: `amir-boot-hub`
- Current verified integration HEAD after this continuity correction: `6d8d45f5a83492ab2922966f647f3c7698c72906` (parent: `92d30a5924e1cff217366c457624eb351f4a35a2`).
- PR #12 was squash-merged into `amir-boot-hub`; merge commit: `b87ba04996df5ea7b5964886243b4d11300e1293`.
- Do not treat `main` as the integration baseline. Do not merge, reset, rebase, retarget, or delete branches without explicit owner approval.

## Projects and source-of-truth documents

| Project | Primary document | Code / workflow |
|---|---|---|
| AMIR EDITION | [AMIR_EDITION.md](AMIR_EDITION.md) | `ats-mini/`; `.github/workflows/build.yml` |
| AMIR BOOT HUB | [AMIR_BOOT_HUB.md](AMIR_BOOT_HUB.md) | `firmware/boot-hub/`; `.github/workflows/boot-hub-ci.yml` |
| AMIR RADIO RESCUE | [BOOT_HUB_TOOLS.md](BOOT_HUB_TOOLS.md) and RADIO RESCUE sections in AMIR_BOOT_HUB.md | `tools/boot-hub/`; `.github/workflows/build-radio-rescue-windows.yml` |

## Verified baseline and evidence

- PR #12: https://github.com/Apr1987/-ats-mini-amir-edition/pull/12
- Merge commit: https://github.com/Apr1987/-ats-mini-amir-edition/commit/b87ba04996df5ea7b5964886243b4d11300e1293
- Continuity Check run 52996942926: success on PR head `2197d16a0f1c53e04a4040665985ea94156375b4`.
- Lint Codebase run 52996935267: success on the same PR head.
- Project Continuity Check run 53000090785: success on integration HEAD `6d8d45f5a83492ab2922966f647f3c7698c72906` after the push trigger was corrected to include `amir-boot-hub`. Job `continuity` and step `Validate continuity records` both completed successfully: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000090785.
- The previous handoff mentioned run `52996935209`; that run is not supported by the evidence available here and is intentionally not cited.
- CI success is not physical-device acceptance. No firmware compile, flash, erase, partition migration, eFuse operation, or hardware modification was performed for this review.

## Branch audit snapshot (2026-12-31)

Live GitHub listed 19 branches. Each non-integration branch was compared against `amir-boot-hub` using GitHub compare metadata. Counts below are branch-only commits first, integration-only commits second. These are ancestry counts, not merge recommendations.

| Branch | Branch-only | Integration-only | Initial finding |
|---|---:|---:|---|
| amir-boot-hub-integration | 39 | 418 | Broad historical divergence; many project files differ |
| amir-boot-hub-usb-backup-gui | 3 | 8 | Unique Windows USB backup GUI and launcher |
| amir-edition | 57 | 9 | AMIR EDITION/UI history; inspect exact unique changes |
| amir-ui-modernization | 53 | 418 | UI-focused history; inspect against current UI |
| boot-hub-catalog-display-20261229 | 219 | 30 | Large BOOT HUB line; catalog/display and architecture files differ |
| boot-hub-hook-ci-guard | 1 | 196 | Unique bootloader-hook link assertion in CI |
| boot-hub-hybrid-architecture | 860 | 30 | Very large BOOT HUB history; requires targeted audit, not bulk merge |
| boot-hub-next-batch-20261229 | 208 | 30 | Large BOOT HUB line; overlaps catalog/display branch history |
| boot-hub-runtime-memory-telemetry | 36 | 418 | Runtime/heap telemetry and receiver changes require review |
| boot-hub-shared-record-selection | 0 | 10 | No branch-only commits; branch is behind |
| boot-hub-stack-buffer-trim | 36 | 418 | Memory/stack-focused history requires review |
| boot-hub-streaming-shape | 7 | 159 | PersianText implementation differs; its listed host test file matches current |
| eeprom | 4 | 1410 | Historical EEPROM/web-storage changes in three receiver files |
| main | 5 | 946 | Five commits reviewed previously; current integration has newer/equivalent work |
| new-parser | 0 | 1021 | No branch-only commits; branch is behind |
| project-continuity | 7 | 3 | Contains the continuity work that was squash-merged; branch remains |
| samu-saml-modes | 1 | 1059 | One unique synchronous-AM commit across ten files |
| upstream | 0 | 1923 | No branch-only commits; branch is behind |
| usb-backup-stack-reuse | 35 | 418 | USB backup / receiver history requires targeted review |

Specific file evidence:
- `amir-boot-hub-usb-backup-gui`: `tools/boot-hub/boot_hub_backup_gui.py` and `AMIR_BOOT_HUB_BACKUP.bat` have different blob SHAs from current branch. The GUI reuses current `usb_backup_client.py`; its own documentation states project-image backup/restore only, not full-flash recovery, and hardware transport remains unvalidated.
- `boot-hub-streaming-shape`: `ats-mini/PersianText.cpp` differs; `firmware/boot-hub/tests/persian_text_tests.cpp` has the same blob SHA as current.
- `eeprom`: `ats-mini/Storage.cpp` differs; Network.cpp and Storage.h are also listed by compare.
- `main`: the five unique commits are documented below; no cherry-pick is recommended.
- `project-continuity`: its branch head is not the current integration head; do not delete it as part of this audit.

This is a first-pass ancestry and changed-file audit, not a semantic review of every changed line in every branch. The unique branches above remain candidates for targeted review. No branch has been merged, deleted, reset, or rewritten.

## Main divergence decision

The five commits unique to `main` were reviewed:
- `2ad8328`: catalog trust-model documentation, superseded by the expanded integration-branch document.
- `6237803`: validator formatting, superseded by later defensive validation.
- `3907b5a`: image-storage CMake integration, already represented in integration CMake.
- `6aff5e9`: allocator host-test integration, already represented in integration host tests.
- `70f318f`: pending power-action cancellation, already handled in integration UI logic.

Decision: do not cherry-pick or merge these commits. Keep the branches separate pending an explicit branch strategy.

## Project status snapshot

### AMIR EDITION
- Source includes Smart Spectrum, cooperative Smart Scanner, Reception History, DX/schedule correlation, Smart Antenna Assistant, bilingual Learning Mode, and localization work.
- Physical LCD, RF, persistence, and antenna workflow acceptance remain incomplete where documented in [AMIR_EDITION.md](AMIR_EDITION.md).

### AMIR BOOT HUB
- Native ESP-IDF application and host-side validation are in development.
- Active receiver partition remains the existing 8 MiB layout. Physical 16 MiB flash capacity does not authorize repartitioning.
- Direct execution remains prototype-only/disabled. Production trust, provisioning, recovery, and hardware gates remain blockers.

### AMIR RADIO RESCUE
- Windows host tools and CI packaging/host regression checks exist.
- Full-flash restore and recovery are not physically validated on ATS Mini V4.
- Successful CI packaging is not proof of safe physical recovery.

## Non-negotiable operating constraints

1. Read `AGENTS.md` and relevant project documentation before changing code.
2. Do not compile firmware unless explicitly requested.
3. Do not create new unit tests unless explicitly requested.
4. Never flash, erase, repartition, write eFuses, or modify hardware without explicit authorization.
5. Preserve project branches and reuse existing code before adding parallel implementations.
6. Keep changes scoped; avoid unrelated formatting and dependency changes.
7. Distinguish source-present, CI-validated, and hardware-validated states.
8. Record evidence using exact commit SHA and workflow/run URL. Never claim a test without naming what ran.
9. If branch relationships are unclear, stop and inspect. Never resolve divergence by guessing.

## Session protocol

At session start:
- Read this file, `TASKS.md`, and `SESSION_HANDOFF.md`.
- Verify live branch heads and current integration HEAD.
- Compare live repository state against the recorded baseline; report drift.
- Select one bounded task from `TASKS.md`.

At session end:
- Update task status and state only from evidence.
- Write a concise handoff with completed work, changed files/commit, checks actually run, blockers, and exact next action.
- Link exact commits and CI runs.

## Last continuity update

- Date: 2026-12-31
- Change: first-pass comparison of all 19 live branches; corrected stale continuity facts and push trigger; continuity check passed on the updated integration HEAD.
- No firmware source was changed and no branch integration/deletion was performed.
