# Project Continuity State

> Canonical index for the three coordinated projects. Update only from verified repository evidence.

## Repository identity

- Repository: `Apr1987/-ats-mini-amir-edition`
- Active integration branch: `amir-boot-hub`
- Source baseline for the semantic branch audit: `666c1e8b5aee1931926605c7290bc996591839a6`. Documentation-only follow-up commits: `74bff9fbac10040035d7ea3f12c08b777d024020`, `4a2c2b593b592139e287f5f5f8b98137de57d7aa`, and `0f9b842e656f47d7f8e6f931d74bd801fe737a56`.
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
- Project Continuity Check run 53000090785: historical success on integration HEAD `6d8d45f5a83492ab2922966f647f3c7698c72906` after the push trigger correction.
- Project Continuity Check run 53000173573: success on current verified HEAD `666c1e8b5aee1931926605c7290bc996591839a6`: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000173573.
- Lint Codebase run 53000173601: success on the same current HEAD: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000173601.
- The previous handoff mentioned run `52996935209`; that run is not supported by the evidence available here and is intentionally not cited.
- CI success is not physical-device acceptance. No firmware compile, flash, erase, partition migration, eFuse operation, or hardware modification was performed for this review.

## Branch audit snapshot (2026-12-31)

The recorded branch inventory contains 20 live branches: the active integration branch plus 19 other branches. All 19 non-integration branches were compared against the live amir-boot-hub head 666c1e8b5aee1931926605c7290bc996591839a6. Counts below are branch-only commits first, integration-only commits second. These are ancestry counts, not merge recommendations.

| Branch | Branch-only | Integration-only | Initial finding |
|---|---:|---:|---|
| amir-boot-hub-integration | 39 | 420 | Broad historical divergence; targeted review required |
| amir-boot-hub-usb-backup-gui | 3 | 10 | GUI exists in current branch in a newer form; no port needed |
| amir-edition | 57 | 11 | Historical AMIR EDITION line; current PersianText blob matches integration |
| amir-ui-modernization | 53 | 420 | UI history is substantially behind current integration |
| boot-hub-catalog-display-20261229 | 219 | 32 | Current UI controller differs and is newer; branch needs selective review only |
| boot-hub-hook-ci-guard | 1 | 198 | Hook-link assertions already exist in current CI |
| boot-hub-hybrid-architecture | 860 | 32 | Very large history; sampled app_main blob matches current, no bulk merge |
| boot-hub-next-batch-20261229 | 208 | 32 | Sampled image-store implementation is older than current |
| boot-hub-runtime-memory-telemetry | 36 | 420 | Sampled ui_runtime blob matches current; broad history remains unreviewed |
| boot-hub-shared-record-selection | 0 | 12 | No branch-only commits; branch is behind |
| boot-hub-stack-buffer-trim | 36 | 420 | Sampled PersianText blob matches current |
| boot-hub-streaming-shape | 7 | 161 | Distinct streaming PersianText implementation; possible AMIR EDITION optimization candidate |
| eeprom | 4 | 1412 | Legacy EEPROM storage code conflicts with current Preferences/NVS storage model |
| main | 5 | 948 | Five unique commits reviewed previously; current integration has newer/equivalent work |
| new-parser | 0 | 1023 | No branch-only commits; branch is behind |
| project-continuity | 7 | 5 | Historical continuity work; retain branch pending owner decision |
| samu-saml-modes | 1 | 1061 | Adds synchronous AM modes SAML/SAMU absent from current receiver code; old baseline |
| upstream | 0 | 1925 | No branch-only commits; branch is behind |
| usb-backup-stack-reuse | 35 | 420 | Sampled USB backup service is older than current implementation |

Semantic review findings and exact file evidence:
- amir-boot-hub-usb-backup-gui: the branch GUI blob 41e1a28c8a361fc2cee31097cacab904d2040e2b and launcher blob c76d538b477b8c2f80c7d7cb1a80966daa4269f6 differ from current. Current GUI blob is 3e30baa19a6af6c737286c21e9be5fc9d94271c8; current launcher blob is e6a7c7679879e09a70b4aef4ed0094d8604de522. Current GUI adds COM-port diagnostic details and current launcher prefers the standalone executable. Current tools/boot-hub/README.md documents the GUI. No transplant is needed.
- boot-hub-streaming-shape: branch ats-mini/PersianText.cpp blob 81fe8ce64f339c849a488a89a1d497e28c32af60 differs from current blob d9d62015a7c62e025a65b8013f975552f1305028; its listed firmware/boot-hub/tests/persian_text_tests.cpp matches current. The branch uses a streaming shaping path and packed direction bitmaps. Current code retains the low-stack path behind AMIR_PERSIAN_TEXT_LOW_STACK; BOOT HUB CMake defines it, but the ATS Mini Makefile and receiver build workflow do not define it. This is a potential receiver optimization gap, not yet an approved change.
- samu-saml-modes: the unique commit adds SAML/SAMU mode constants, menu behavior, synchronous patch handling, and remote/manual updates. Current ats-mini/Common.h defines FM/LSB/USB/AM only. The feature is potentially valuable, but its one-commit branch is 1061 integration commits behind and its old Remote.cpp/storage APIs are incompatible with current architecture. Do not cherry-pick; review the feature requirements and port selectively only after approval.
- eeprom: branch ats-mini/Storage.cpp begins with the legacy EEPROM implementation, while current storage uses Preferences/NVS and LittleFS. Direct replacement is unsafe and not recommended.
- boot-hub-hook-ci-guard: current .github/workflows/boot-hub-ci.yml already checks bootloader_after_init, bootloader_hooks_include, and AMIR_BOOT_HOOK; the old branch adds no needed guard.
- Sampled BOOT HUB blobs: boot-hub-hybrid-architecture app_main.cpp matches current (f27f7e5e888879bc54c63ca38858167366bca0b6); boot-hub-runtime-memory-telemetry ui_runtime.cpp matches current (c85c20cbcc485ddfeffe7c7fb29a1e9263574831); boot-hub-catalog-display-20261229 ui_controller.cpp and boot-hub-next-batch-20261229 esp_partition_project_image_store.cpp are older than current; usb-backup-stack-reuse usb_backup_service.cpp is older than current. These samples do not constitute a full semantic audit of every file in those large branches.
- main: the five unique commits are documented below; no cherry-pick is recommended.

This remains a targeted semantic audit, not a line-by-line review of every changed file in every divergent branch. No branch has been merged, deleted, reset, or rewritten.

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
- Change: compared all 19 non-integration branches in the 20-branch inventory; performed targeted semantic review of the highest-value candidates; corrected continuity records and CI trigger; continuity validation passed.
- No firmware source was changed and no branch integration/deletion was performed.


## Follow-up semantic review (2026-12-31)

- Persian shaping: the current ats-mini/PersianText.cpp already contains the low-stack implementation behind AMIR_PERSIAN_TEXT_LOW_STACK (current blob d9d62015a7c62e025a65b8013f975552f1305028). The streaming-shape branch's file is different (blob 81fe8ce64f339c849a488a89a1d497e28c32af60), but its key difference includes a different Yeh glyph mapping and the branch test expectations differ from current. Do not replace the current file. The ATS Mini Makefile defines only DEBUG and optional LILYGO_SI473X; no active definition of AMIR_PERSIAN_TEXT_LOW_STACK was found in the receiver build workflow or repository code search. BOOT HUB's separate CMake configuration does define the macro. Enabling it in the receiver remains a candidate requiring existing test coverage and stack/output equivalence review; no build or test was run in this pass.
- SAML/SAMU: the old branch adds mode constants 4/5, synchronous AM setup through rx.setSSBConfig, SAM-specific AGC/AVC, calibration, and DSP patch reload tracking (loadedSync). Current Common.h has only four mode constants; current squelch persistence packs four modes into one 32-bit value in Storage.cpp, and current patch loader uses a different boolean-returning API (loadSSBPatch). The old feature cannot be cherry-picked safely. A future port needs an explicit storage migration/versioning plan, mode-index/array audit, DSP patch lifecycle design, and SI4732 hardware validation.
- CI: on commit 9502fa1e2eb842282298b87a5ad698bb725d8603, Project Continuity Check run 53001184591 succeeded and Lint Codebase run 53001184658 succeeded. The lint job's Prek step completed successfully. Links: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53001184591 and https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53001184658.
- Scope: no firmware source changes, firmware compilation, unit-test execution, flashing, partition/eFuse operation, hardware changes, or branch integration/deletion occurred in this review.


## Live management snapshot (2026-12-31)

- Current integration HEAD at the time of this update: `ec2fbca11bccd42c9d389be1afaada4e2fe56260`.
- Last existing source-bearing CI evidence: receiver Build Firmware run `52825687754` and BOOT HUB CI run `52825687650` on `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`, both successful; RADIO RESCUE Windows package run `52847830238` on `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`, successful. See `SESSION_HANDOFF.md` for job-level scope. Documentation-only commits after those source baselines have no corresponding push CI runs; no new CI result is claimed for them.
- Repository governance: 20 branches; zero open pull requests; all 20 branches report `protected=false`. The integration cannot read detailed branch-protection configuration (403), so do not infer more than the branch flags. Enabling protection or changing merge policy remains an owner decision.
- Recursive tree comparisons against six large historical BOOT HUB branches found no historical-only paths. Current integration has later additions and selected source improvements; full semantic review of every changed historical blob is not claimed. No bulk merge or cherry-pick is recommended.
- Three-project readiness remains differentiated: AMIR EDITION has passing existing native/build CI but physical LCD/RF/persistence acceptance remains open; BOOT HUB has passing existing host/ESP-IDF CI but production trust-key provisioning, recovery proof, and direct-execution release gates remain closed; RADIO RESCUE has passing Windows host packaging/smoke tests but physical full-flash read, interrupted USB handling, and restore validation remain open.
- No firmware source, active partition table, production trust key, hardware, flash, or eFuse was changed during this management audit. No new tests were added and no new local firmware compilation was performed.


## Management review completion (2026-12-31)

- Management review baseline: `16fbe0dfb24922a434f8c4431ccc69c82d14fe8c` on `amir-boot-hub`.
- Repository continuity, branch inventory/tree reconciliation, selected historical BOOT HUB source review, current CI evidence, and three-project readiness/blocker records are complete to the decision threshold. No missing historical-only repository paths or justified source transplant were found. This does not claim exhaustive line-by-line review of every blob on every historical branch.
- AMIR EDITION: existing native test and three-profile build CI passed on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`; physical LCD/RF/persistence acceptance remains open.
- AMIR BOOT HUB: existing partition-audit and ESP-IDF OSPI/QSPI/rollback CI passed on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`; production trust-key provisioning, tamper-negative acceptance, partition migration decision, and physical recovery/fault testing remain open. Direct execution remains disabled.
- AMIR RADIO RESCUE: existing Windows portable package and smoke tests passed on source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`; complete physical 16 MiB backup, independent read consistency, USB interruption behavior, and controlled restore remain open.
- Owner decision still required: whether to enable branch protection/change merge policy. All 20 branches are currently unprotected and there are no open pull requests. No branch setting was changed.
- No firmware or tool source code, active partition map, production key, hardware, flash or eFuse was changed during this management review. No new tests or local firmware builds were run.
- Historical note: this statement applied only to the earlier documentation snapshot and is superseded by the latest live reconciliation at the end of this file.


## Authoritative live snapshot (2026-12-31, final reconciliation)

- Verified live branch HEAD: `eb46774f2083bdde9275642e9be287a5c3c7a574`. This supersedes all earlier HEAD values and intermediate snapshots in this document.
- The exact HEAD above has successful push-triggered checks: Project Continuity Check run `53007573004` (job `continuity`, step `Validate continuity records`, success) and Lint Codebase run `53007573025` (job `lint`, step `Prek`, success). Links: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53007573004 and https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53007573025.
- The current `TASKS.md` and `SESSION_HANDOFF.md` were re-read at this HEAD. This reconciliation supersedes stale statements that the latest documentation commit had no push workflow runs.
- The management phase is closed only at the repository/documentation/readiness decision threshold. It does not mean the three products are technically complete or hardware accepted.
- Remaining work is classified as owner decisions, physical acceptance gates, and optional deeper line-by-line semantic review of historical changed blobs. The latter was not represented as exhaustive and is not a blocker to the current owner priority decision because no branch integration is proposed.
- No firmware/tool source, workflow, branch topology, protection setting, partition, trust key, flash, eFuse, or hardware was changed in this reconciliation. No firmware build or new test was run; the two cited CI runs are successful checks on this exact documentation HEAD.


## Authoritative live reconciliation (2026-12-31, latest verified pre-documentation batch HEAD)

This section supersedes every earlier statement in this file about the current integration HEAD and the latest documentation CI status. Earlier snapshots remain historical records, not live status.

- Live branch: `amir-boot-hub`
- Verified HEAD: `005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568`
- Commit: https://github.com/Apr1987/-ats-mini-amir-edition/commit/005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568
- Project Continuity Check run `53009024013`: completed successfully on this exact HEAD; job `continuity` and step `Validate continuity records` succeeded.
- Lint Codebase run `53009024036`: completed successfully on this exact HEAD; job `lint` and step `Prek` succeeded.
- Both runs are push-triggered checks on this exact HEAD. These validate repository continuity structure and lint only; they do not constitute firmware builds, product regression coverage, or hardware acceptance.

### Current evidence classification

| Area | Source present / reviewed | CI evidence | Hardware acceptance | Release status |
|---|---|---|---|---|
| AMIR EDITION | Features documented in source; selected source review completed | Existing native tests and OSPI/QSPI/T-Embed matrix passed on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754` (run `52825687754`) | LCD/RTL, RF, persistence, antenna workflows remain open | Not release-ready |
| AMIR BOOT HUB | Core manager, staged execution, catalogue validation and recovery policy are present; production trust and recovery gates remain closed | Existing partition audit and ESP-IDF OSPI/QSPI/rollback CI passed on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754` (run `52825687650`) | Trust provisioning, tamper-negative acceptance, physical recovery/fault testing remain open | Not production/release-ready |
| AMIR RADIO RESCUE | Windows backup/manifest/verification/restore guards and host tests are present | Windows portable package and smoke tests passed on tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2` (run `52847830238`) | Independent backup consistency read, full post-write readback, USB/power interruption and controlled restore remain unproven | Not recovery-product-ready |

### Reconciled open management and technical gates

1. Owner decision: choose which projects continue or pause. No feature development is authorized by this snapshot.
2. Owner decision: branch protection and merge policy. Current branch metadata reports `protected=false`; no settings were changed.
3. Historical-branch semantic audit is targeted, not exhaustive. Six large branches have complete recursive-tree comparisons with no historical-only paths, but not every differing blob was reviewed line-by-line. No merge/transplant is currently justified.
4. Receiver low-stack Persian shaping is implemented behind a macro but is not enabled in the receiver build configuration; enabling it requires an approved compatibility/equivalence review.
5. SAML/SAMU remains a candidate for a separately designed port, not a safe cherry-pick; storage migration, mode indexing, DSP lifecycle and hardware validation are unresolved.
6. BOOT HUB production catalogue key provisioning, signed-app/direct-execution trust, partition migration/recovery strategy and physical fault acceptance remain release blockers.
7. RADIO RESCUE physical full-flash consistency/readback and restore acceptance remain open.

No firmware/tool source, workflow, branch topology, protection setting, partition table, production key, flash, eFuse or hardware was changed by this reconciliation. No firmware compilation or new test was run. The two CI runs above are the only checks claimed on this exact documentation HEAD.


## Cross-project dependency and ownership map (2026-12-31)

The three names are coordinated products in one repository, not three independent copies of the same firmware.

| Project | Primary runtime / artifact | Direct dependency boundary | Shared or adjacent assets | What must not be conflated |
|---|---|---|---|---|
| AMIR EDITION | Arduino receiver firmware for ATS Mini V4 / SI4732 | Owns receiver behavior, radio control, LCD UI, memories, web UI and receiver partition layout | Reuses shared ATS Mini hardware/display concepts and is the baseline hardware target | Receiver firmware CI is not BOOT HUB firmware validation |
| AMIR BOOT HUB | Separate ESP-IDF manager application | Does not require AMIR EDITION to be installed as its runtime; it reuses selected ATS Mini display/UI source where practical | Owns project registry, catalogue, image store, boot control, installation policy and project-image backup coordination | Staged project-image backup is not full-chip recovery; direct execution remains disabled |
| AMIR RADIO RESCUE | Windows host-side ROM-serial utility | Operates independently of the installed receiver firmware using ESP32-S3 ROM serial access | Shares device identity / flash assumptions with BOOT HUB recovery planning | Full 16 MiB flash backup/restore is distinct from BOOT HUB project-image backup and does not validate BOOT HUB installation |

### Shared contracts and boundaries

- Hardware identity: all three target the ATS Mini V4 ESP32-S3 family, but board/profile checks remain mandatory; the LILYGO T-Embed receiver build is a separate target and must not be treated as ATS Mini hardware acceptance.
- Flash geometry: physical flash is documented as 16 MiB while the active receiver partition map remains 8 MiB. The unused upper area is not automatically available for BOOT HUB storage.
- Trust: catalogue RSA signature validation, package SHA-256 identity binding, ESP application signed-on-boot verification, and full-flash backup SHA-256 are separate trust/integrity layers.
- Recovery: RADIO RESCUE full-chip image recovery, BOOT HUB project-image backup/restore, OTA rollback and direct-execution recovery have different scopes and must keep separate acceptance evidence.
- Toolchain: receiver firmware uses its Arduino build workflow; BOOT HUB uses ESP-IDF 5.5.6 CI profiles; RADIO RESCUE uses the pinned Windows Python packaging workflow.

### Reconciled outstanding gates and owners

| Gate | Owner / authority | Required evidence before closure |
|---|---|---|
| Project continue/pause priority | User / project owner | Explicit selection; no assistant inference |
| Branch protection and merge policy | User / repository owner | Explicit approval; no settings changed |
| Production catalogue trust root | User / security owner | Independently verified public-key fingerprint and approved provisioning |
| Direct execution / signed-app boot trust | Project owner + hardware/security validation | Exact production bootloader configuration, signed-image acceptance and controlled recovery tests |
| Partition migration / BOOT HUB install | Project owner + hardware acceptance | Approved map, verified full backup, migration and rollback/recovery evidence |
| RADIO RESCUE physical recovery | Project owner + sacrificial/test device | Independent read consistency, interruption tests, post-write verification and controlled restore |
| Receiver LCD/RF/persistence acceptance | Project owner + ATS Mini V4 | Device observations against the AMIR_EDITION acceptance checklist |
| Historical branch exhaustive semantic audit | Repository maintainer | Explicitly scoped review of remaining changed blobs; no integration required unless a concrete missing fix is found |

No code or workflow changes are authorized by this map. The current source/CI evidence and physical acceptance status remain separate.


## Refreshed branch ancestry snapshot (2026-12-31)

Compared all 19 non-integration branches against the live integration branch after the latest documentation reconciliation. Live integration HEAD at this comparison: `184e04b13953152e1ed3d339feec496efd34f821`. Counts below are **branch-only commits first, integration-only commits second**. They describe ancestry only, not merge suitability. Compare responses for large histories may cap their per-file list at 300 entries; those file lists are not treated as complete semantic diffs.

| Branch | Branch-only | Integration-only |
|---|---:|---:|
| amir-boot-hub-integration | 39 | 463 |
| amir-boot-hub-usb-backup-gui | 3 | 53 |
| amir-edition | 57 | 54 |
| amir-ui-modernization | 53 | 463 |
| boot-hub-catalog-display-20261229 | 219 | 75 |
| boot-hub-hook-ci-guard | 1 | 241 |
| boot-hub-hybrid-architecture | 860 | 75 |
| boot-hub-next-batch-20261229 | 208 | 75 |
| boot-hub-runtime-memory-telemetry | 36 | 463 |
| boot-hub-shared-record-selection | 0 | 55 |
| boot-hub-stack-buffer-trim | 36 | 463 |
| boot-hub-streaming-shape | 7 | 204 |
| eeprom | 4 | 1455 |
| main | 5 | 991 |
| new-parser | 0 | 1066 |
| project-continuity | 7 | 48 |
| samu-saml-modes | 1 | 1104 |
| upstream | 0 | 1968 |
| usb-backup-stack-reuse | 35 | 463 |

This refresh changes ancestry counts only. It does not alter the earlier semantic findings or authorize merge, cherry-pick, rebase, reset or branch deletion. In particular, large-branch semantic review remains targeted rather than exhaustive.


## Historical branch semantic audit (2026-12-31)

### Scope and method

- Baseline: live `amir-boot-hub` HEAD `b2a61a75e6d11b8b39a4418e701b7097b70b1b34`.
- Compared all 19 other repository branches against the integration branch.
- Retrieved complete recursive trees for all branches; every tree response reported `truncated=false`.
- Compared shared blob identities, reviewed branch-exclusive commit changes and high-risk source differences, and checked historical versus current test inventories.
- Counts below are historical-branch-only commits after merge base and shared paths with different blob IDs. Blob counts include documentation, test and source files; they are not counts of missing features.

| Historical branch | Branch-only commits | Different shared blobs | Historical-only paths |
|---|---:|---:|---:|
| amir-boot-hub-integration | 39 | 19 | 0 |
| amir-boot-hub-usb-backup-gui | 3 | 4 | 0 |
| amir-edition | 57 | 3 | 0 |
| amir-ui-modernization | 53 | 3 | 0 |
| boot-hub-catalog-display-20261229 | 219 | 112 | 0 |
| boot-hub-hook-ci-guard | 1 | 74 | 1 |
| boot-hub-hybrid-architecture | 860 | 39 | 0 |
| boot-hub-next-batch-20261229 | 208 | 115 | 0 |
| boot-hub-runtime-memory-telemetry | 36 | 15 | 0 |
| boot-hub-shared-record-selection | 0 | 25 | 0 |
| boot-hub-stack-buffer-trim | 36 | 17 | 0 |
| boot-hub-streaming-shape | 7 | 71 | 0 |
| eeprom | 4 | 42 | 2 |
| main | 5 | 33 | 0 |
| new-parser | 0 | 62 | 0 |
| project-continuity | 7 | 6 | 0 |
| samu-saml-modes | 1 | 59 | 1 |
| upstream | 0 | 4 | 0 |
| usb-backup-stack-reuse | 35 | 19 | 0 |

Historical-only paths:
- `boot-hub-hook-ci-guard`: `firmware/boot-hub/main/PersianText.cpp`. This is a stale duplicate location; current CMake compiles the canonical `ats-mini/PersianText.cpp`. The branch's actual unique commit is a CI hook-link assertion, and the current `firmware/boot-hub/ci/build-idf-profiles.sh` already checks the hook symbols and marker in the bootloader map/binary.
- `eeprom`: `ats-mini/tft_setup.h` and `changelog/114.added.md`. They are legacy branch artifacts, not missing current runtime modules.
- `samu-saml-modes`: `changelog/+synchronous-am.added.md`. This documents a feature whose code is still branch-only.

### Findings: no missing BOOT HUB core transplant

The historical catalog-display / next-batch / hybrid branches contain earlier versions of current BOOT HUB modules. The current integration is materially more defensive in the reviewed security, storage and recovery paths:

- Project registry: current code checks both banks, sequence ambiguity/equivocation and read failures; scans the full pool before treating an invalid registry as empty; and reports indeterminate commits while retaining affected image extents. Older branch versions do not provide the complete current fail-closed behavior.
- Installer and image verification: current code uses streaming SHA-256 with bounded updates, explicit abort/finalization and stricter package size/alignment/identity validation. Historical whole-image verification paths are superseded.
- Catalog transport: current cancellation cleanup releases abandoned completed payload state, so a cancelled refresh cannot permanently block subsequent refreshes.
- Catalog and boot policy: current code tightens device project-ID constraints and preserves fault history for unrelated projects.
- Partition validation: current audit checks the BOOT HUB manager image against both Factory and OTA0 rollback capacity. The older candidate validator checked less.
- Resource behavior: current code retains task/heap telemetry and reduces stack buffers in image-store, installer and USB paths. The historical buffer-reuse change is present, including the later `kMaxPayload` frame-limit correction.
- The older 8 MiB candidate placed the factory and OTA0 roles differently; current candidate CSVs and CI checks express the selected manager/rollback arrangement. Both candidate tables remain experimental and are not production permission to migrate.

The historical receiver differences reviewed in Draw, EIBI, OTA, Scan, Web and Persian text are also represented in the current receiver source with later safety refinements: strict UTF-8 handling, safe reverse traversal, bounded snapshot serialization, OTA length checks, scan-step guards, mute-state preservation and retaining the last complete scan after an aborted sweep. The modernized theme and responsive web UI are present in the current branch. No receiver source transplant is justified from these older branches.

### Test and documentation comparison

- The reviewed C++ test inventories have no historical test cases removed from the current versions; current suites add failure injection for read/erase/write/read-back faults, catalog rollback/equivocation, streaming verification, uncertain registry commits and recovery conditions.
- Python test inventories show stronger current checks for boot-record validation, partition geometry, project identity, staged-target verification and registry/transaction failure behavior. Three old launch-coordinator tests were replaced by stricter preparation-versus-commit and target-identity cases.
- The current design documents contain later corrections and additional sections for memory telemetry, partition capacity, execution gates and trust provisioning. Historical design proposals are not evidence of current implementation.
- This audit compared test inventories and the relevant changed test cases; it does not claim that every historical prose-only line in every archived document was independently revalidated.

### Two receiver / legacy findings

1. `samu-saml-modes` has one branch-exclusive commit, `218b01c2e1aea38ede39160c032ba38e137fb0a9`, adding SAML/SAMU synchronous-AM modes. It adds mode-specific AGC/AVC/soft-mute/squelch handling, SSB patch lifecycle tracking, calibration mapping and NVS keys. It is not present in the current receiver. The code has no accompanying test additions in that commit and has no hardware acceptance evidence. It is a candidate for a separately designed port, not a safe cherry-pick.
2. The legacy `eeprom` branch adds binary EEPROM backup/restore around the old EEPROM persistence model. Its `eepromWriteBinary` checks only that the supplied size is not larger than EEPROM, but then loops over the full EEPROM size. A shorter buffer can therefore be read past its end. The current receiver uses Preferences/NVS; do not transplant the legacy implementation.

### Windows GUI correction

The BOOT HUB project-image Backup GUI is already integrated in the current branch. It is not a missing historical feature. The current version adds read-only COM-port details beyond the older branch snapshot, and Windows package/smoke-test run `52847830349` succeeded. This does not constitute physical USB or restore acceptance.

### Disposition

- No cherry-pick, merge, rebase, reset, branch deletion or source change is recommended from this audit.
- The only substantive branch-only product feature identified for future consideration is SAML/SAMU synchronous AM, subject to a compatibility design, tests and physical SI4732 validation.
- Physical acceptance remains open for all device-write/recovery paths.
- No firmware compilation, new test execution, flash, erase, partition migration, eFuse operation or branch-policy change was performed in this audit.
