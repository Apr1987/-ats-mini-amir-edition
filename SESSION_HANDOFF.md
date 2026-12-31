# Session Handoff

## Current session

- Repository: `Apr1987/-ats-mini-amir-edition`
- Branch: `amir-boot-hub`
- Source-audit baseline HEAD: `7c9f6507122c72d4233766f6d552a55b612d7499`.
- Exact-baseline Project Continuity Check: run `53017194852`; the required-record validation step passed, but the overall workflow was still in progress at last inspection.
- Exact-baseline Lint Codebase: run `53017194810`; Prek was still running at last inspection.
- Both workflows validate documentation structure and lint only. They do not establish firmware compilation, BOOT HUB ESP-IDF validation, Windows packaging or physical-device acceptance.
- The management reconciliation commits after the baseline are documentation-only. The final HEAD and its workflow results must be re-fetched after those commits.
- Cross-project boundaries: AMIR EDITION receiver source, BOOT HUB ESP-IDF manager, and Windows host utilities are distinct deliverables. RADIO RESCUE is a host-side recovery companion, not a runtime firmware dependency. BOOT HUB project-image USB transfer is distinct from full-flash rescue.
- No source code, workflow, test, partition, hardware or device state was changed in this reconciliation.
- Do not claim the whole project suite is CI-validated at the final HEAD: path-filtered receiver, BOOT HUB and Windows packaging workflows have not run for these documentation-only changes.

## Completed source review

- Catalog HTTPS transport, bounds, redirect policy, detached signature handling, JSON decoder and RSA-3072+ verifier.
- NVS catalog sequence persistence, replay/equivocation rejection, read-back and fail-closed behavior.
- Streaming package hash, flash write/read-back, redundant project registry and uncertain-commit retention.
- Two-sector boot journal, boot policy and bootloader Direct selector.
- Direct Kconfig gate, OSPI/QSPI defaults, compile-only Direct profile, rollback candidate profile and experimental 8/16 MiB partition maps.
- Recorded source-level positive controls and release blockers in [PROJECT_STATE.md](PROJECT_STATE.md), and actionable gates in [TASKS.md](TASKS.md).

## RADIO RESCUE audit conclusions

- Backup currently performs one full 16 MiB read; no independent read-consistency check exists.
- Restore validates image, manifest, capacity and MAC before write, but has no independent full-image post-write readback.
- The existing 21 Python test methods are host-side and mock device operations. The Windows workflow runs those tests and package smoke checks; neither proves physical recovery.
- The last recorded Windows package/smoke run `52847830238` is tied to tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`, not the current documentation HEAD.

## Key conclusions

- Direct project execution remains disabled in default profiles. The CI Direct profile is compile-only and leaves signed-app gates closed.
- Catalog anti-rollback is NVS-domain protection, not protection against full-flash restore, NVS erase or trust-root replacement.
- RSA signed-app verification without hardware Secure Boot does not protect the bootloader from physical replacement.
- Active receiver partition map remains the existing 8 MiB layout; BOOT HUB pool/journal maps are experimental candidates only. No migration is authorized.
- No physical signature, journal power-cut, boot handoff, rollback or recovery acceptance has been performed.
- Project-image USB backup is not a full-device recovery image.

## Next action

Management audit and evidence reconciliation are complete to the documented scope. The owner should now select which of AMIR EDITION, AMIR BOOT HUB and AMIR RADIO RESCUE continues or pauses. Do not begin feature development until that direction is given. Hardware, production-key, partition and recovery gates remain separately blocked and require their own explicit approvals.


## Handoff template

- Branch and exact HEAD SHA:
- Completed:
- Commit:
- Checks run and results:
- Hardware actions (if any, with explicit authorization):
- Open blocker:

## Safety constraints

- No firmware compile or new tests unless explicitly requested.
- No flash, erase, repartition, eFuse or hardware changes without explicit approval.
- No merge, rebase, reset, branch deletion, retargeting or branch-policy changes without explicit approval.
- Keep source review, CI validation and hardware acceptance distinct.


## AMIR EDITION / BOOT HUB evidence boundary handoff (2026-12-31)

- AMIR EDITION product claims and receiver build workflow reviewed. Current receiver workflow runs native tests and three compile profiles, but existing run `52825687754` is tied to its recorded historical source commit, not automatically to later documentation HEADs.
- Reception history is implemented in `ats-mini/History.cpp` with a dual-header/checksummed bounded journal and per-write readback. Existing `TestHistoryJournal.cpp` tests journal helpers, not the LittleFS-backed implementation/migration and physical flash behavior.
- BOOT HUB host-test CMake and ESP-IDF workflow were reviewed. Host tests cover selected policy/UI components; they do not prove ESP-IDF adapters on real hardware. Hardware checklist remains controlling for first read-only session and subsequent gated tests.
- Confirmed application composition still uses session-only Wi-Fi credential storage, unavailable ProjectManager backup adapter, and separate project-image USB endpoint. Do not describe this endpoint as full-flash recovery.
- No compile, tests, firmware build, hardware operation, flash write, partition change or eFuse action was performed in this audit pass.
- The exact CI runs on prior HEAD `603ade0dba841059fe4dcd3abe7cc7f9daa4d588` completed successfully: continuity `53015465225` and lint `53015465275`. New documentation commits require live re-verification of HEAD and CI.
