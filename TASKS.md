# Project Task Register

This is the shared task register for AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE. Keep tasks outcome-based and small enough to verify. A checked box requires evidence; source code presence alone is not hardware acceptance.

Status key: `[ ]` open · `[x]` completed with evidence · `[~]` in progress · `[?]` blocked/needs owner decision.

## Cross-project / repository

- [x] Review the five commits unique to `main` against `amir-boot-hub`; all five are superseded or represented by newer/equivalent integration-branch work. No cherry-pick or merge is recommended. The branch divergence itself remains intentionally unresolved pending an owner decision; see [PROJECT_STATE.md](PROJECT_STATE.md).
- [ ] Decide whether and how branch protection should be enabled after checking current repository permissions and the owner's preferred merge policy.
- [ ] Keep this register aligned with the three project documents and live GitHub state.

## AMIR EDITION

- [ ] Hardware-validate Smart Scanner cancellation, tuning/audio restoration, and resume behavior on ATS Mini V4.
- [ ] Hardware-validate Reception History persistence, interrupted-write recovery, and flash-wear behavior.
- [ ] Hardware-validate Smart Antenna Assistant with controlled same-frequency/band/mode antenna comparisons.
- [ ] Validate Persian/English UI, learning cards, Signal Coach, font coverage, and layout on the physical 320x170 LCD.
- [ ] Run the required receiver build matrix only when explicitly authorized to compile; record exact profiles, commit, and CI evidence.
- [ ] Update the detailed phase checklist in [AMIR_EDITION.md](AMIR_EDITION.md) only when a listed acceptance criterion is actually met.

## AMIR BOOT HUB

- [ ] Complete independent review and provisioning plan for the production catalogue signing public-key fingerprint; keep the private key offline.
- [ ] Prove catalogue and package tamper rejection through the existing validation pipeline.
- [ ] Finalize and audit candidate partition geometry without changing `ats-mini/partitions.csv`.
- [ ] Close production trust, rollback, selector, and recovery gates before enabling direct execution.
- [ ] Validate OSPI/QSPI builds and artifact/memory/partition reports through existing CI; no firmware compile without explicit owner approval.
- [ ] Design a controlled hardware acceptance plan using a sacrificial/test unit and verified full-flash backup before any installation or migration proposal.

## AMIR RADIO RESCUE

- [ ] Physically validate complete 16 MiB read, read-back consistency, and SHA-256 backup verification on ATS Mini V4.
- [ ] Validate USB disconnect and interrupted-read behavior on hardware.
- [ ] Validate restore only after a separately approved, device-matched recovery test plan; no restore operation is authorized by this task.
- [ ] Keep the Windows package labelled host/CI-validated, not hardware recovery-proven, until physical evidence exists.

## Work log

### 2026-12-31
- [x] Inspect repository state and current integration commit.
- [x] Read `AGENTS.md`, development guidance, and the three project-level technical documents.
- [x] Establish this task register on isolated branch `project-continuity`.
- [x] Validate the continuity records and confirm both initial CI checks pass.
- [x] Review the five commits unique to `main`; record why they should not be cherry-picked.
