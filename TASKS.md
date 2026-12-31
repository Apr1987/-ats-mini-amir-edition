# Project Task Register

Current actionable register for AMIR EDITION, AMIR BOOT HUB, AMIR RADIO RESCUE and shared repository governance. Historical work logs are preserved in Git history; this file lists current state only.

Status key: `[ ]` open · `[x]` completed with evidence · `[~]` in progress · `[?]` owner decision / blocked.

## Shared repository and governance

- [x] Compare all 19 non-integration branches against `amir-boot-hub`; record tree/ancestry results and targeted semantic findings in [PROJECT_STATE.md](PROJECT_STATE.md).
- [x] Review the five commits unique to `main`; no merge or cherry-pick is justified.
- [x] Confirm current receiver and BOOT HUB source trees do not require bulk historical branch integration.
- [x] Correct continuity workflow push triggering and verify the current documentation HEAD checks.
- [x] Establish project boundaries and cross-project dependencies in [PROJECT_STATE.md](PROJECT_STATE.md).
- [~] Optional exhaustive line-by-line semantic review of every changed blob in large historical branches. Not a release blocker while no branch integration is proposed; do not claim it complete.
- [?] Owner decision on branch protection and merge policy. No repository setting may be changed without explicit approval.
- [x] Verify current integrated HEAD `cddf8531aa4cfd4f10cd1fd9340ccc77b632871a` and exact-HEAD continuity/lint runs `53015743074` and `53015743723`; neither is treated as firmware or hardware validation.
- [x] Complete targeted cross-project dependency and evidence-boundary review; document source/protocol boundaries and per-project release status in [PROJECT_STATE.md](PROJECT_STATE.md).
- [x] Reconcile this task register with the reviewed source, CI workflows and physical acceptance gates; unresolved technical and owner decisions remain open.
- [ ] Owner selects which projects continue and which pause. Do not begin feature development before that direction.

## AMIR EDITION

- [ ] On ATS Mini V4, validate Smart Scanner cancel/pause/resume, retuning and audio/mute restoration.
- [ ] Validate Reception History persistence, interrupted-write recovery and flash-wear behavior.
- [ ] Validate Smart Antenna Assistant using controlled same-frequency/band/mode comparisons.
- [ ] Validate Persian/English UI, font glyph coverage, Signal Coach thresholds and 320x170 LCD layout.
- [x] Existing CI evidence: run `52825687754` passed native unit tests and OSPI/QSPI/LilyGO T-Embed build profiles on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`. This is historical source-specific evidence, not validation of the latest docs HEAD.
- [~] Review the existing `AMIR_PERSIAN_TEXT_LOW_STACK` path for receiver enablement using existing tests and output/stack equivalence. No build-flag change is authorized by this task.

## AMIR BOOT HUB

- [ ] Review and approve the production catalogue public-key fingerprint and provisioning process; private signing key remains offline.
- [ ] Demonstrate catalogue and package tamper rejection with the existing validation pipeline and approved release key.
- [ ] Finalize candidate partition geometry and migration/recovery plan without changing `ats-mini/partitions.csv`.
- [ ] Keep direct execution disabled until signed-app trust, selector, rollback and recovery gates are proven.
- [ ] Define a controlled hardware acceptance plan using a sacrificial/test unit and verified full-flash backup.
- [x] Existing CI evidence: run `52825687650` passed partition audit and ESP-IDF OSPI/QSPI/rollback profiles on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`. This is historical source-specific evidence, not physical acceptance.
- [ ] Validate project-image USB Serial/JTAG backup/restore, disconnect handling and power-interruption recovery on hardware.

## AMIR RADIO RESCUE

- [x] Existing Windows portable package/smoke evidence: run `52847830238` passed on tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`.
- [x] Existing BOOT HUB project-image Backup GUI package/smoke evidence: run `52847830349` passed on the same recorded tool-source commit.
- [ ] Validate exact 16 MiB backup on a sacrificial/test ATS Mini V4.
- [ ] Establish a safe independent read-consistency method and capture evidence. Account for possible flash mutation and ensure the target is held in a stable ROM-loader state during comparison.
- [ ] Design and review a post-write full-image verification strategy before any controlled restore.
- [ ] Validate USB disconnect, power interruption, controlled restore, and post-restore boot/recovery on a device-matched test unit.
- [ ] Keep the product labelled host/CI-validated, not hardware recovery-proven, until the physical gates pass.

- [x] Review RADIO RESCUE backup/verify/restore/partition-inspection source, existing host tests and Windows workflow scope against HEAD `0d2102c44f59c1a4886ede448697beeb27864098`; record exact evidence and limitations in [PROJECT_STATE.md](PROJECT_STATE.md).
- [ ] Design a safe independent backup read-consistency method, including stable ROM-loader state and legitimate flash-mutation considerations.
- [ ] Design and review independent post-write full-image verification before any controlled restore.
- [ ] Find or run the Windows portable workflow against the current tool-source revision when tool code next changes; documentation-only HEAD `0d2102c...` has continuity/lint evidence, not a new RADIO RESCUE package run.

### Evidence-boundary follow-up from source/workflow audit

- [x] Cross-check AMIR EDITION feature claims against product contract, source/docs and the receiver build workflow; record source/CI/hardware distinctions in [PROJECT_STATE.md](PROJECT_STATE.md).
- [x] Confirm the LittleFS history journal codec has an existing host test, while the actual `History.cpp` file/migration/write path is not exercised by that codec test; keep interrupted-write and flash-wear acceptance open.
- [x] Cross-check BOOT HUB host-test scope, ESP-IDF CI stages and hardware-entry checklist; record adapter and physical acceptance limits in [PROJECT_STATE.md](PROJECT_STATE.md).
- [ ] Complete controlled device acceptance for AMIR EDITION features and BOOT HUB hardware integration; no physical acceptance is claimed.

## Optional feature candidates

- [?] SAML/SAMU synchronous-AM: design only after mode-array/index audit, NVS migration/versioning, DSP patch lifecycle and SI4732 hardware acceptance plan. Do not cherry-pick the historical branch.
- [?] PersianText low-stack receiver path: existing source path only; assess current tests and output/stack equivalence before considering build-flag activation.
- [x] Reject legacy EEPROM branch transplant: it conflicts with current Preferences/NVS and contains an unsafe short-input binary-write path.

## Safety constraints

- No firmware compile unless explicitly requested.
- No new unit tests unless explicitly requested.
- No flash, erase, partition migration, eFuse operation or hardware modification without explicit approval.
- No merge, rebase, reset, branch deletion, retargeting or branch-policy change without explicit approval.
- Do not mark a task complete from source presence alone. Record exact commit and check scope for CI evidence.

## Work log

### 2026-12-31
- [x] Consolidated current project state, task register and session handoff into canonical documents; continuity and lint checks passed on commit `2c9a21f9c442684f476903535d74fcf6598851e8`.
- [x] Reviewed BOOT HUB catalog transport/decoder/signature/sequence store, package verifier/installer, project image store, redundant registry, boot journal, boot policy, bootloader selector, Kconfig defaults, CI build profiles and candidate partition tables.
- [x] Recorded source-level security controls and explicit trust, rollback, partition and physical recovery boundaries in [PROJECT_STATE.md](PROJECT_STATE.md).
- [ ] Obtain owner-approved production catalog and ESP signed-app trust roots; verify exact production-generated configuration.
- [ ] Complete physical fault-injection and recovery acceptance on a sacrificial board.
- [ ] Complete full-flash backup/restore acceptance before any partition or boot-chain write.
- [ ] Continue remaining management review before asking the owner to prioritize the three projects.
