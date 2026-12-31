# Project Task Register

Shared task register for AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE. A checked box requires evidence; source presence alone is not hardware acceptance.

Status key: `[ ]` open · `[x]` completed with evidence · `[~]` in progress · `[?]` blocked/needs owner decision.

## Cross-project / repository

- [x] Compare all 19 live branches against `amir-boot-hub` and record ancestry counts plus changed-file evidence in [PROJECT_STATE.md](PROJECT_STATE.md). This is a first-pass audit, not semantic review of every diff.
- [x] Review the five commits unique to `main`; no cherry-pick/merge recommended because integration contains newer or equivalent work.
- [x] Correct continuity workflow push trigger so continuity changes on `amir-boot-hub` are checked.
- [x] Verify Project Continuity Check run 53000090785 succeeds on updated integration HEAD `6d8d45f5a83492ab2922966f647f3c7698c72906`.
- [ ] Semantically review candidate branch work: USB backup GUI, streaming Persian text, synchronous-AM mode, EEPROM changes, hook CI guard, and BOOT HUB architecture/catalog branches.
- [ ] Decide separately whether branch protection should be enabled, after checking permissions and preferred merge policy.
- [ ] Keep this register aligned with the three project documents and live GitHub state.

## AMIR EDITION

- [ ] Hardware-validate Smart Scanner cancellation, tuning/audio restoration, and resume behavior on ATS Mini V4.
- [ ] Hardware-validate Reception History persistence, interrupted-write recovery, and flash-wear behavior.
- [ ] Hardware-validate Smart Antenna Assistant with controlled same-frequency/band/mode antenna comparisons.
- [ ] Validate Persian/English UI, learning cards, Signal Coach, font coverage, and layout on the physical 320x170 LCD.
- [ ] Run the required receiver build matrix only when explicitly authorized to compile; record exact profiles, commit, and CI evidence.
- [ ] Update detailed acceptance criteria in [AMIR_EDITION.md](AMIR_EDITION.md) only when met.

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
- [ ] Keep Windows package labelled host/CI-validated, not hardware recovery-proven, until physical evidence exists.

## Work log

### 2026-12-31
- [x] Inspect live repository state and verify integration HEAD `92d30a5924e1cff217366c457624eb351f4a35a2`.
- [x] Compare all 19 listed branches against `amir-boot-hub`; record counts and first-pass findings.
- [x] Confirm the USB backup GUI branch contains unique GUI/launcher files not present in the integration branch.
- [x] Confirm the streaming-shape branch has a distinct `ats-mini/PersianText.cpp`; its listed BOOT HUB test file matches current.
- [x] Confirm the EEPROM branch has distinct receiver storage/network files.
- [x] Correct continuity workflow trigger and stale handoff/state records.
- [x] Inspect Project Continuity Check run 53000090785; job and validation step succeeded.
