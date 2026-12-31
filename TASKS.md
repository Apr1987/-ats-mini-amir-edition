# Project Task Register

Shared task register for AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE. A checked box requires evidence; source presence alone is not hardware acceptance.

Status key: `[ ]` open · `[x]` completed with evidence · `[~]` in progress · `[?]` blocked/needs owner decision.

## Cross-project / repository

- [x] Compare all 19 non-integration branches (20 live branches including `amir-boot-hub`) against the live integration HEAD and record ancestry counts plus selected semantic findings in [PROJECT_STATE.md](PROJECT_STATE.md).
- [x] Review the five commits unique to `main`; no cherry-pick/merge recommended because integration contains newer or equivalent work.
- [x] Correct continuity workflow push trigger so continuity changes on `amir-boot-hub` are checked.
- [x] Verify Project Continuity Check run 53000173573 and Lint Codebase run 53000173601 both succeed on integration HEAD `666c1e8b5aee1931926605c7290bc996591839a6`.
- [x] Complete decision-focused review of large historical BOOT HUB branch trees: no historical-only paths exist; selected security, storage, installer, image-store, Wi-Fi and USB differences were checked and current implementations are later/safer in the reviewed cases. No cherry-pick or bulk merge is indicated. Exhaustive line-by-line review of every historical blob is intentionally not claimed because no branch merge is proposed.
- [x] Confirm the current USB backup GUI and launcher supersede the older `amir-boot-hub-usb-backup-gui` branch versions; no transplant needed.
- [~] Review enablement of the existing low-stack PersianText implementation in the ATS Mini receiver. Current code already contains the implementation; receiver Makefile/workflow do not define its macro. Validate using existing tests before changing build flags.
- [~] Design a selective SAML/SAMU port only after storage migration, mode-index/array, DSP patch lifecycle, and hardware-validation requirements are specified. Old branch is incompatible as a whole.
- [x] Reject direct EEPROM branch replacement because it uses the legacy EEPROM storage model instead of current Preferences/NVS.
- [?] Branch protection and merge policy require an explicit owner decision; all 20 branches currently report unprotected. No settings were changed.
- [x] Compare complete recursive trees of `amir-edition` and `amir-boot-hub`; account for all path/content differences without merging branches.
- [x] Reconcile this task register and the three project status/handoff documents against the live GitHub state; remaining owner/hardware gates are explicitly recorded.

## AMIR EDITION

- [ ] Hardware-validate Smart Scanner cancellation, tuning/audio restoration, and resume behavior on ATS Mini V4.
- [ ] Hardware-validate Reception History persistence, interrupted-write recovery, and flash-wear behavior.
- [ ] Hardware-validate Smart Antenna Assistant with controlled same-frequency/band/mode antenna comparisons.
- [ ] Validate Persian/English UI, learning cards, Signal Coach, font coverage, and layout on the physical 320x170 LCD.
- [x] Verify existing receiver CI evidence on source commit `4c7bc3a`: native unit tests and OSPI, QSPI, and LilyGO T-Embed build profiles passed (run 52825687754). No new firmware build was initiated during this management pass; future builds remain subject to explicit owner authorization.
- [ ] Update detailed acceptance criteria in [AMIR_EDITION.md](AMIR_EDITION.md) only when met.

## AMIR BOOT HUB

- [ ] Complete independent review and provisioning plan for the production catalogue signing public-key fingerprint; keep the private key offline.
- [ ] Prove catalogue and package tamper rejection through the existing validation pipeline.
- [ ] Finalize and audit candidate partition geometry without changing `ats-mini/partitions.csv`.
- [ ] Close production trust, rollback, selector, and recovery gates before enabling direct execution.
- [x] Verify existing BOOT HUB CI on source commit `4c7bc3a`: partition audit and ESP-IDF OSPI/QSPI/rollback profiles passed (run 52825687650). No new firmware build was initiated during this management pass.
- [ ] Design a controlled hardware acceptance plan using a sacrificial/test unit and verified full-flash backup before any installation or migration proposal.

## AMIR RADIO RESCUE

- [ ] Physically validate complete 16 MiB read, read-back consistency, and SHA-256 backup verification on ATS Mini V4.
- [ ] Validate USB disconnect and interrupted-read behavior on hardware.
- [ ] Validate restore only after a separately approved, device-matched recovery test plan; no restore operation is authorized by this task.
- [ ] Keep Windows package labelled host/CI-validated, not hardware recovery-proven, until physical evidence exists.

## Work log

### 2026-12-31
- [x] Inspect live repository state and verify integration HEAD `92d30a5924e1cff217366c457624eb351f4a35a2`.
- [x] Compare all 19 non-integration branches (20 live branches including `amir-boot-hub`) against the current integration head; refresh ancestry counts.
- [x] Confirm current integration already contains newer GUI/launcher versions than the historical GUI branch.
- [x] Confirm the streaming-shape branch has a distinct `ats-mini/PersianText.cpp`; the listed BOOT HUB test file matches current, and the low-stack macro is not enabled in the receiver build flags.
- [x] Confirm the EEPROM branch uses an obsolete EEPROM storage model incompatible with current Preferences/NVS.
- [x] Correct continuity workflow trigger and stale handoff/state records.
- [x] Inspect Project Continuity Check run 53001083336 on documentation HEAD `c2125e7440084da2b455c8b23a5be35c258d08c2`; job and validation step succeeded.
- [x] Lint Codebase run 53001184658 on documentation HEAD 9502fa1e2eb842282298b87a5ad698bb725d8603 completed successfully.

- [x] Inspect synchronous-AM branch scope and confirm SAML/SAMU is absent from current receiver mode definitions; do not cherry-pick its old architecture.
- [x] Confirm hook-link assertions are already present in current BOOT HUB CI.
- [x] Verify source baseline `666c1e8b5aee1931926605c7290bc996591839a6`: Project Continuity Check run 53000173573 and Lint Codebase run 53000173601 both succeeded. Documentation-only follow-up commits are recorded in PROJECT_STATE.md.

- [x] Confirm current ats-mini/PersianText.cpp already contains the low-stack path behind a build macro; compare the old streaming branch's glyph mapping and test expectations; do not replace current file.
- [x] Identify receiver persistence impact of SAML/SAMU: current squelch storage packs exactly four modes; old branch requires six. Port remains blocked on a migration and hardware-validation design.
- [x] Verify Project Continuity Check run 53001184591 and Lint Codebase run 53001184658 both succeeded on commit 9502fa1e2eb842282298b87a5ad698bb725d8603.


- [x] 2026-12-31: Verify `amir-boot-hub` HEAD `4448f058ecdbe95f138a0fa3bf2e3f73105c8402`; lint and continuity checks both succeeded (runs 53006060692 and 53006060766).
- [x] 2026-12-31: Compare complete recursive Git trees for `amir-boot-hub` (489 entries) and `amir-edition` (482 entries), with neither response truncated. The seven paths present only on `amir-boot-hub` are BOOT HUB/continuity additions; there are no `amir-edition`-only paths. The six differing path entries reduce to four directory-tree hashes plus two documented files: `BOOT_HUB_TOOLS.md` (corrected Windows stack on integration) and `tools/boot-hub/README.md` (new Windows USB project-backup documentation). No source-code blob divergence was found in this tree comparison; no merge or cherry-pick is indicated.


### 2026-12-31 management audit follow-up
- [x] Verify Project Continuity Check run 53006790145 and Lint Codebase run 53006790169 succeeded on integration HEAD edcf73f3db67d4230da4032696c6ac7afb3c55c1.
- [x] Reconfirm complete recursive-tree parity accounting against amir-edition: seven BOOT HUB/continuity-only paths, zero AMIR EDITION-only paths, and two shared documentation blob differences; no source divergence or merge requirement.
- [x] Read-only review of direct-execution default-off gate, catalog trust-key default-empty gate, registry/journal fail-closed persistence paths, experimental partition candidate warnings, and RADIO RESCUE host-only CI scope.
- [x] Complete decision-focused targeted semantic review of priority historical BOOT HUB differences and reconcile project status/task records. Exhaustive line-by-line review of every changed blob is explicitly not claimed; no branch integration is proposed.
- [x] Prepare the per-project management/readiness report and preserve the owner decision on continue vs pause; do not select project priorities on the owner's behalf.


### 2026-12-31 branch and release-evidence follow-up
- [x] Inventory all 20 live branches and confirm there are no open pull requests; record that all branches currently report unprotected.
- [x] Retrieve existing CI evidence for receiver/BOOT HUB source commit 4c7bc3a: BOOT HUB partition audit + ESP-IDF OSPI/QSPI passed; receiver unit tests and OSPI/QSPI/LilyGO T-Embed build profiles passed.
- [x] Retrieve existing RADIO RESCUE Windows x64 package/smoke-test success for source commit a20ccf4.
- [~] Continue semantic review of changed blobs in large historical branches; full-tree comparison shows no historical-only paths, but not every changed blob has been line-by-line reviewed.
- [?] Branch-protection/merge-policy decision remains with owner; do not change settings without explicit approval.


### 2026-12-31 RADIO RESCUE and documentation follow-up
- [x] Review RADIO RESCUE backup/manifest/restore guard implementation and existing tests; record exact host-only protections and remaining physical read/restore acceptance gaps.
- [x] Verify AMIR BOOT HUB Backup GUI Windows package run 52847830349 and RADIO RESCUE Windows package run 52847830238 succeeded on the latest tool-source commit.
- [x] Remove duplicate AMIR EDITION status text and refresh the documented latest integrated receiver CI evidence.
- [~] Physical RADIO RESCUE validation remains open: complete 16 MiB read, independent read consistency, USB interruption recovery, and controlled restore on a device-matched test unit.


### Final management reconciliation (2026-12-31)
- [x] Verify live `amir-boot-hub` HEAD `eb46774f2083bdde9275642e9be287a5c3c7a574`.
- [x] Verify Project Continuity Check run `53007573004` and Lint Codebase run `53007573025` both succeeded on that exact HEAD, including continuity validation and Prek steps.
- [x] Reconcile the prior stale note claiming the latest documentation commit had no push workflow runs; that note is superseded by the exact evidence above.
- [x] Close the management/readiness handoff at the owner-decision threshold. The three projects retain their separately listed hardware, trust, recovery, and acceptance tasks; no technical completion is implied.
- [ ] Owner to select which project(s) continue and which pause. No feature development or device operation should begin before that direction and any required explicit authorizations.


### Authoritative reconciliation (2026-12-31, live HEAD)

This section supersedes older "final" handoff entries that cite earlier integration heads or say that the latest documentation commit had no push-triggered CI.

- [x] Verify live `amir-boot-hub` HEAD `005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568`.
- [x] Verify Project Continuity Check run `53009024013` on that exact HEAD: job `continuity` and validation step succeeded.
- [x] Verify Lint Codebase run `53009024036` on that exact HEAD: job `lint` and Prek step succeeded.
- [x] Reconcile the prior stale latest-HEAD and CI statements in the continuity record by establishing this section as the authoritative live snapshot.
- [ ] Owner decision: select which projects continue and which pause. No feature development is authorized before this direction.
- [?] Owner decision: branch protection / merge policy. No repository governance settings changed.
- [~] Remaining technical gates stay open as listed under the three project sections above; CI success does not close physical acceptance.
- [~] Historical semantic review remains targeted, not exhaustive. Do not describe it as a complete line-by-line audit.
- [ ] RADIO RESCUE physical acceptance: independent full-flash read consistency, post-write readback, interruption behavior and controlled restore.
- [ ] BOOT HUB production trust provisioning, signed execution/recovery gates, and physical fault/recovery acceptance.
- [ ] AMIR EDITION physical LCD/RTL, RF, persistence and antenna workflow acceptance.

No source code, workflow, partition, hardware, flash or eFuse was changed. No firmware compile or new tests were run in this reconciliation.


### 2026-12-31 comprehensive management reconciliation

- [x] Re-fetch the live integration branch and verify the exact HEAD before making documentation changes.
- [x] Re-fetch all three continuity records, all three project/tool documents, README, AGENTS.md and the active workflow definitions.
- [x] Verify the latest continuity and lint workflow jobs and their validation steps on the exact pre-reconciliation HEAD.
- [x] Correct the stale RADIO RESCUE CI run reference in AMIR_EDITION.md.
- [x] Rewrite BOOT_HUB_TOOLS.md to distinguish implemented RADIO RESCUE functionality from planned general-purpose flasher/browser features; explicitly record the missing independent read and post-write readback evidence.
- [x] Add the cross-project dependency, shared-contract and ownership/gate map to PROJECT_STATE.md.
- [x] Update the current project evidence classification and preserve source-CI versus hardware-acceptance distinctions.
- [~] Complete line-by-line semantic review of all remaining changed blobs in large historical branches. This remains deliberately open; tree parity and targeted samples do not prove exhaustive semantic equivalence.
- [~] Obtain physical ATS Mini V4 acceptance evidence for receiver, BOOT HUB and RADIO RESCUE gates. These cannot be closed by repository-only work.
- [?] Owner decisions remain required for project priority, branch protection/merge policy, production trust provisioning and any device operation.

No firmware compile, new test, source-code edit, workflow edit, flash, erase, partition migration, eFuse operation, branch deletion, merge or rebase was performed in this reconciliation.


### Historical branch semantic audit (2026-12-31)

- [x] Compare all 19 historical branches with complete recursive trees and record exact path/blob differences.
- [x] Review BOOT HUB security, registry, installer, catalogue, boot-policy, partition, memory and USB source differences across the large historical branches.
- [x] Review the receiver-side Draw, EIBI, OTA, Scan, Web and Persian-text differences and confirm current safety refinements.
- [x] Compare core C++ and Python test inventories; confirm current suites retain or strengthen the reviewed historical cases.
- [x] Verify the historical bootloader-hook CI guard is present in the current build script.
- [x] Verify the Windows project-image Backup GUI is already integrated and its Windows package/smoke-test run succeeded.
- [x] Identify and document the legacy EEPROM binary-write bounds defect; reject transplant.
- [~] SAML/SAMU synchronous-AM remains a branch-only feature candidate. It needs a separate compatibility design, test coverage and physical SI4732 acceptance before implementation.
- [~] Physical recovery and receiver acceptance remain open; repository comparison cannot close them.

No source code, workflow, partition table, branch topology or branch policy was changed. No firmware compile or new test run was performed.
