# Session Handoff

This file is the single carry-over note between sessions. Replace the current-session section at the end of each session; preserve older history only when it explains an important decision.

## Current session

- Date: 2026-12-31
- Branch: `amir-boot-hub`
- Starting HEAD: `666c1e8b5aee1931926605c7290bc996591839a6`
- Final HEAD: pending verification after this handoff update.
- Goal: continue semantic branch audit and refresh stale continuity records.
- Completed: compared all 19 non-integration branches (20 total including `amir-boot-hub`); confirmed the current backup GUI supersedes the old GUI branch; identified the streaming PersianText path as a possible receiver optimization gap; identified SAML/SAMU as a potentially valuable but old/incompatible feature candidate; classified the EEPROM branch as obsolete for current storage; confirmed the bootloader-hook CI guard already exists; sampled large BOOT HUB branches and found several key files identical to or older than current integration; refreshed branch counts and CI evidence.
- Files changed: `.github/workflows/project-continuity.yml`, `PROJECT_STATE.md`, `TASKS.md`, `SESSION_HANDOFF.md`.
- Firmware source changed: no.
- Firmware compiled: no.
- Hardware accessed/modified: no.
- Destructive operations: none.
- Branches merged, deleted, reset, or rewritten: none.

## Evidence and limitations

- PR #12 was squash-merged: https://github.com/Apr1987/-ats-mini-amir-edition/pull/12
- Merge commit: https://github.com/Apr1987/-ats-mini-amir-edition/commit/b87ba04996df5ea7b5964886243b4d11300e1293
- Project Continuity Check run 52996942926 succeeded on PR head `2197d16a0f1c53e04a4040665985ea94156375b4`.
- Lint Codebase run 52996935267 succeeded on that same PR head.
- Project Continuity Check run 53000173573 completed successfully on starting HEAD `666c1e8b5aee1931926605c7290bc996591839a6`: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000173573
- Lint Codebase run 53000173601 completed successfully on the same HEAD: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000173601
- Previous reference `52996935209` is unverified and has been removed from the continuity record.
- Branch comparisons are first-pass ancestry and file-change metadata. They do not constitute line-by-line semantic review or approval to merge.

## Candidate branch findings

- amir-boot-hub-usb-backup-gui: current integration already contains a newer GUI and launcher; no transplant needed.
- boot-hub-streaming-shape: current PersianText already contains the low-stack path behind AMIR_PERSIAN_TEXT_LOW_STACK. The historical branch has a distinct glyph mapping and differing test expectations; do not replace current code. Receiver Makefile/workflow do not define the macro, while BOOT HUB CMake does. Candidate: evaluate enabling the existing path with current tests and output/stack equivalence review.
- samu-saml-modes: adds SAML/SAMU synchronous AM, but old implementation requires mode arrays, AGC/AVC, DSP patch lifecycle and storage changes. Current squelch persistence packs four modes into 32 bits; six-mode support requires a deliberate schema migration. No cherry-pick.
- eeprom: legacy EEPROM implementation is incompatible with current Preferences/NVS storage; do not transplant.
- boot-hub-hook-ci-guard: current BOOT HUB CI already checks hook symbols and marker.
- Sampled BOOT HUB branches: key boot selector, boot policy, catalog repository, and boot-chain design files match current; sampled installer and USB backup files are older. Large branches remain only partially reviewed.
- main: five unique commits reviewed and judged superseded/equivalent on integration branch; no cherry-pick.

## Latest verification

- On commit 9502fa1e2eb842282298b87a5ad698bb725d8603, Project Continuity Check run 53001184591 succeeded: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53001184591
- Lint Codebase run 53001184658 succeeded, including Prek: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53001184658
- No firmware build, unit-test execution, flashing, partition/eFuse operation, or hardware change was performed.

## Next action

1. Finish the semantic review of unique files in large BOOT HUB branches, prioritizing trust, storage, bootloader, recovery, and update paths.
2. Prepare a no-change design note for enabling the existing low-stack PersianText path in the receiver, with risks and existing test coverage.
3. Prepare a separate SAML/SAMU port design covering settings migration and SI4732 hardware validation.
4. Do not merge or delete branches without owner approval. Do not compile firmware or alter hardware/partitions without explicit authorization.

## Handoff template

- Date:
- Branch and exact HEAD SHA:
- Goal:
- Completed:
- Files changed:
- Commit:
- Checks run and results:
- Hardware actions (if any, with explicit authorization):
- Open blocker:
- Exact next action:


## Follow-up audit record (2026-12-31, continuation)

- Verified live integration HEAD before this record: `c39074fa16bf4323590e37b04e333cd271a56b27`.
- Rechecked the two CI runs associated with the latest recorded documentation commit: Project Continuity Check run 53001519078 and Lint Codebase run 53001519013 both completed successfully.
- Continued targeted review of `amir-boot-hub-integration`, `boot-hub-catalog-display-20261229`, `boot-hub-next-batch-20261229`, `boot-hub-stack-buffer-trim`, and `usb-backup-stack-reuse`. The current `project_boot_selector.c` blob matches the integration branch; current `catalog_repository.cpp` also matches it. The sampled image-store and installer files on catalog-display are materially shorter/older than current. Do not transplant them.
- Corrected a misleading first-pass observation: current `repository_project_installer.cpp` is the installer implementation (327 lines); `usb_backup_service.cpp` is a separate 648-line file. The current installer is not a USB-backup file. No source defect was established by the earlier mismatched parallel result.
- USB backup stack-trim branch: its `usb_backup_service.cpp` differs from current only by removal of the current task stack high-water reporting block (11 unique source lines). Current code reports the watermark during real USB traffic and warns below 512 bytes; no monitoring task is added. Keep current diagnostics unless a measured reason says otherwise.
- PersianText: receiver Makefile defines only `DEBUG` and optional `LILYGO_SI473X`; BOOT HUB CMake defines `AMIR_PERSIAN_TEXT_LOW_STACK=1`. Three receiver call sites in `Draw.cpp` use separate static 1025-byte shaped/visual buffers, so the existing non-overlap streaming path is applicable there. The overlap fallback remains in the implementation. Existing `TestPersianText.cpp` has no explicit dual-path equivalence test, and no build, test, or benchmark was run. Next safe step is a design/acceptance checklist; enabling the macro still requires owner approval.
- SAML/SAMU port audit: current mode constants are FM=0, LSB=1, USB=2, AM=3. Current `Menu.cpp` has four-element `steps`, `defaultStepIdx`, `bandwidths`, and `defaultBwIdx` tables. Current `isSSB()` is a range check that excludes future mode IDs 4 and 5. Current `currentSquelch` has four entries and `Storage.cpp` packs them into the four bytes of one 32-bit NVS value. Old SAML/SAMU branch instead stores separate `SamlSquelch` and `SamuSquelch` keys. A safe port must preserve the existing packed four-byte value and add two backward-compatible keys, with bounds validation for saved band/memory modes.
- Old SAML/SAMU code uses `loadedSync` to force an SSB DSP patch reload when entering/leaving synchronous detection. Current `Patches.cpp` uses a boolean-returning `loadSSBPatch()`; the old branch uses `loadPatch()`. Port the lifecycle concept, not the old call. Old receiver setup maps SAML to LSB and SAMU to USB and enables the synchronous AFC/AVC configuration. Hardware validation on the SI4732 remains mandatory before acceptance.
- No firmware source, build configuration, tests, partition data, hardware, or branch topology was changed in this continuation. No merge, deletion, rebase, reset, compile, flash, erase, or eFuse operation occurred.
- Exact next work: complete a read-only audit of unique trust/recovery/update/storage files in the large historical BOOT HUB branches; then prepare a bounded port specification for SAML/SAMU and a low-stack PersianText acceptance checklist. Do not modify firmware or enable the macro without explicit owner approval.


## Security and recovery audit continuation (2026-12-31)

- Audited current catalog trust path in `catalog_refresh_coordinator.cpp`, `esp_idf_catalog_document_decoder.cpp`, `esp_idf_catalog_sequence_store.cpp`, `esp_idf_catalog_document_transport.cpp`, and `app_main.cpp`.
- Catalog refresh sequence is: bounded HTTPS document + detached signature fetch; verify exact document bytes using configured RSA public key (minimum 3072 bits) and SHA-256/PKCS#1 v1.5; strict schema-v2 decode; validate catalog entries; accept (sequence, exact-document digest) in dedicated NVS namespace; only then publish catalog.
- Anti-rollback behavior: lower sequence rejected; same sequence with different digest rejected as equivocation; same sequence and same digest accepted idempotently; persistent record read-back checked; NVS initialization/corruption/unavailability fails closed. This is signed network-catalog replay resistance while NVS state and trust root remain intact, not protection against full-flash restoration.
- Critical production-readiness gate confirmed: `app_main.cpp` supplies `CONFIG_AMIR_BOOT_HUB_CATALOG_PUBLIC_KEY_PEM`; online refresh is disabled when URL or public key is missing. `CATALOG_KEY_MANAGEMENT.md` explicitly states the production trust root has not been provisioned and requires out-of-band public-key fingerprint verification and owner approval. Do not generate, inject, rotate, or approve a key without explicit owner action.
- Direct execution trust-chain document states that registry SHA-256 is only integrity/binding; authenticity additionally requires bootloader `esp_image_verify()` with the intended signed-on-boot RSA configuration, followed by the bootloader's actual image-load verification. Direct execution remains a prototype until exact production sdkconfig, key provisioning, image signature, and physical recovery/fault tests are proven.
- `ADR-0003-catalog-anti-rollback.md` explicitly limits the implemented anti-rollback guarantee: it does not protect against restoring an older complete flash image, erasing NVS, or replacing the trust root; no hardware monotonic counter/eFuse protection is claimed.
- No trust key, sdkconfig, partition table, bootloader, firmware source, test, hardware, or eFuse was changed. No build or flash was run.
- Outstanding release gates: provision and independently verify production catalog public-key fingerprint; verify exact production bootloader signed-on-boot/RSA configuration and image signature acceptance; perform controlled physical recovery and fault-injection tests on recoverable hardware. Keep Direct execution disabled until these gates pass.


## Follow-up session: three-project continuity and documentation audit (2026-12-31)

- Verified live integration branch HEAD before this pass: `95a02a334a1cdf610a20b3d4a5239f7c863a353a`.
- Verified Project Continuity Check run `53004089903` and Lint Codebase run `53004089824` completed successfully on that HEAD.
- Reconfirmed the three project source-of-truth locations: AMIR EDITION (`ats-mini/`), AMIR BOOT HUB (`firmware/boot-hub/`), and AMIR RADIO RESCUE (`tools/boot-hub/`).
- Found and corrected a concrete RADIO RESCUE documentation drift in `BOOT_HUB_TOOLS.md`: it described Python 3.12+/PySide6 while the checked-in Windows workflow and GUI use Python 3.11 x64 and CustomTkinter. The correction was committed as `29b21f0122af59acaeedf6ed68e49e4ed3f4a192`.
- Verified the corrected documentation against `radio_rescue_gui.py`, `requirements-rescue.txt`, and `.github/workflows/build-radio-rescue-windows.yml`.
- Verified four previously outstanding BOOT HUB files are byte-identical between `amir-boot-hub` and `amir-boot-hub-integration`: `esp_idf_https_package_source.cpp`, `hooks.c`, and both 8 MiB/16 MiB candidate partition CSVs. No transfer is required.
- Confirmed `amir-edition` remains divergent from `amir-boot-hub` (57 branch-only commits and 23 integration-only commits in the current comparison). Do not merge, rebase, or cherry-pick wholesale; continue targeted semantic review.
- The documentation-only commit `29b21f0122af59acaeedf6ed68e49e4ed3f4a192` did not produce workflow runs because the current workflow path filters do not include `BOOT_HUB_TOOLS.md`. No test or build is claimed for that commit.
- No firmware source, build configuration, partition table, hardware, device flash, or eFuse was changed. No compile or hardware operation was performed.

## Next action

Continue the bounded semantic audit of the remaining unique files in the large divergent BOOT HUB branches, then review AMIR EDITION's 57 branch-only commits in grouped file-level batches. Keep RADIO RESCUE hardware validation explicitly blocked until owner-run device evidence exists. Do not merge branches or compile firmware without explicit approval.


## AMIR EDITION branch content audit (2026-12-31)

- Compared `amir-edition` against the current `amir-boot-hub` branch. Git reports divergence (57 commits ahead on `amir-edition`, 25 commits behind); this is a history/ancestry divergence and must not be resolved with a blind merge.
- Retrieved and compared the final blob SHA for every one of the 33 paths returned by the branch comparison, including receiver source files, workflows, documentation, vendored SI4735 library files, changelog entries, BOOT HUB build/audit files, and Windows flasher files/tests.
- All 33 compared paths have identical blob SHAs on both branches. No missing implementation or file-level content delta was found in the comparison's reported path set; no cherry-pick or content transfer is justified from these paths.
- The two branch tips have different tree SHAs, so do not claim the complete repository trees are identical. Further investigation is required to account for the remaining tree-level difference before declaring branch parity.
- No source or firmware changes were made during this audit.


## Recursive branch-tree audit (2026-12-31)

- Verified `amir-boot-hub` live HEAD before this record: `4448f058ecdbe95f138a0fa3bf2e3f73105c8402`.
- Checked the commit's GitHub Actions check-runs: lint run `53006060692` and Project Continuity Check run `53006060766` both completed successfully.
- Compared full recursive Git trees for `amir-boot-hub` and `amir-edition`; both API responses were complete (`truncated=false`). `amir-boot-hub` has 489 entries and `amir-edition` 482.
- Seven paths exist only on `amir-boot-hub`: `.github/workflows/build-boot-hub-backup-windows.yml`, `.github/workflows/project-continuity.yml`, `PROJECT_STATE.md`, `SESSION_HANDOFF.md`, `TASKS.md`, `tools/boot-hub/AMIR_BOOT_HUB_BACKUP.bat`, and `tools/boot-hub/boot_hub_backup_gui.py`. There are no `amir-edition`-only paths.
- The remaining six differing path records are four directory tree hashes (parents of the above differences) plus two actual shared-file content differences: `BOOT_HUB_TOOLS.md` and `tools/boot-hub/README.md`. `BOOT_HUB_TOOLS.md` on integration contains the verified Python 3.11 x64/CustomTkinter stack correction; `tools/boot-hub/README.md` contains the additional Windows USB project-backup interface documentation. No differing receiver or BOOT HUB firmware source blob was identified by the full tree comparison.
- Conclusion: the earlier tree-SHA mismatch is fully accounted for by these BOOT HUB/continuity additions and two documentation differences. This is not evidence of missing AMIR EDITION source. Do not merge/rebase branches merely to equalize tree hashes; preserve their intentional project-specific additions.
- Updated `TASKS.md` to record this completed comparison. No firmware/source code, build configuration, partition data, hardware, flash, or eFuse was changed; no firmware compilation or unit tests were run.


## Management and safety-gate audit (2026-12-31)

- Verified live `amir-boot-hub` HEAD: `edcf73f3db67d4230da4032696c6ac7afb3c55c1`.
- Verified GitHub Actions push runs on that exact HEAD: Project Continuity Check run `53006790145` and Lint Codebase run `53006790169`; both completed with conclusion `success`. This is documentation/continuity and lint evidence, not firmware or hardware acceptance.
- Repeated the complete recursive-tree comparison against `amir-edition`: both trees are untruncated; 489 entries versus 482. The seven integration-only paths are BOOT HUB/continuity additions, there are no AMIR EDITION-only paths, and the only shared-file blob differences are `BOOT_HUB_TOOLS.md` and `tools/boot-hub/README.md`. The previously observed tree-SHA difference is fully accounted for; no source transfer or branch merge is justified.
- Read-only review of the current bootloader hook and project selector confirms direct project execution is compile-time gated by `CONFIG_AMIR_BOOT_HUB_DIRECT_EXECUTION`, whose Kconfig default is `n`; the selector also requires the signed-app RSA boot/update configuration before reading the project journal or attempting direct boot. The Kconfig explicitly labels this experimental and requires recovery/power-loss validation. Do not enable it.
- Read-only review of catalog configuration confirms the HTTPS URL and catalog public-key PEM default to empty. `app_main.cpp` disables online refresh if either is absent. Production trust-root provisioning and out-of-band fingerprint verification remain open owner/security gates; no key was created or changed.
- Reviewed the registry and boot journal persistence paths: two-bank registry selection rejects conflicting/ambiguous states; persistence reads back writes and returns an indeterminate status when the inactive bank cannot be proven erased. Boot journal storage validates the exact partition identity and reads back committed records. These are source-level observations only; power-cut behavior and flash fault handling have not been physically proven.
- Read both experimental 8 MiB and 16 MiB candidate CSVs. Their comments explicitly prohibit production selection/flash; the 16 MiB candidate also calls out LittleFS/settings/coredump relocation and migration as unverified. The active receiver partition table was not changed.
- Rechecked RADIO RESCUE's Windows workflow: it builds Python 3.11 x64/CustomTkinter portable executables and performs host smoke tests, including the fail-closed install guard. This does not prove complete 16 MiB device read, physical USB interruption recovery, or restore safety.
- No firmware source, build configuration, partition table, signing key, branch topology, hardware, flash, or eFuse was changed. No local firmware compile or device operation was performed. No new tests were created.
- Remaining management gates before asking the owner to choose project priorities: complete the targeted semantic review of the remaining unique files in large BOOT HUB historical branches; reconcile the task register and project status documents against live evidence; verify the RADIO RESCUE and AMIR EDITION CI evidence relevant to their latest source commits; prepare one concise per-project readiness/blocker report. Hardware-only acceptance items remain explicitly blocked and cannot be closed by repository review.


## Historical branch follow-up and CI evidence (2026-12-31)

- Read-only full-tree inventory was repeated for six large/historical BOOT HUB branches against live `amir-boot-hub`: `boot-hub-hybrid-architecture`, `boot-hub-runtime-memory-telemetry`, `boot-hub-catalog-display-20261229`, `boot-hub-next-batch-20261229`, `usb-backup-stack-reuse`, and `amir-boot-hub-integration`. All six recursive tree responses were complete. None contained a path absent from current integration; current integration had 15 to 64 additional path entries depending on branch. This does not mean all differing blobs were semantically reviewed.
- The hybrid-architecture tree had 39 changed shared blobs; selected current implementations were checked against the historical versions. Current `esp_idf_project_command_worker.cpp` adds bounded task stack-watermark diagnostics; current `esp_idf_wifi_driver.cpp` adds internal/PSRAM heap snapshots; current image-store and installer paths reduce readback stack buffers (1024 to 128 bytes and 1024 to 256 bytes respectively). The current USB backup service retains stack-watermark diagnostics absent from the historical stack-reuse variant. No sampled historical implementation was found to contain a missing feature requiring transplant.
- The catalog-display and next-batch trees are substantially behind the current branch (their recursive trees have 425 entries each, versus 489 current entries); selected image-store and installer implementations are shorter in the historical branch (77 versus 209 lines; 191 versus 327 lines). Earlier targeted checks also found the sampled current boot policy, control service, execution path, registry, verifier and boot-record storage either identical to integration or newer than catalog-display. Do not bulk-merge these branches.
- Existing CI evidence was retrieved for the last source-bearing commits, without triggering new builds: on receiver/BOOT HUB integration commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`, BOOT HUB CI run `52825687650` passed partition-audit and ESP-IDF 5.5.6 OSPI/QSPI jobs; Build Firmware run `52825687754` passed unit tests and all three receiver build profiles (OSPI, QSPI, LilyGO T-Embed). On RADIO RESCUE GUI commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`, Windows package run `52847830238` passed its portable x64 build and smoke-test job. These are CI/host evidence only, not physical device acceptance.
- Repository governance snapshot: 20 branches are present; all 20 report `protected=false`; there are zero open pull requests. The linked GitHub integration cannot read the branch-protection detail endpoint (403), so only the branch object's protected flag is confirmed. Do not enable branch protection or alter merge policy without owner approval.
- The two most recent documentation commits are `ffb81469d7dee067f5ae1e3bea08bc73c4b69e48` and `d2147b267c5ebb20f070ec3425ba041a408df212`; the latter is the verified live HEAD. GitHub returned no push workflow runs for the latest commit, so no CI result is claimed for it.
- Remaining review boundary: the large branch trees contain many changed blobs (especially catalog-display/next-batch); the current branch has no historical-only paths, and samples show the active integration generally contains later code, but a complete line-by-line semantic review of every changed blob is still open. The final management report must preserve this distinction and list branch protection as an owner decision.


## RADIO RESCUE and AMIR EDITION documentation cross-check (2026-12-31)

- Reviewed `radio_rescue.py` and its existing host regression suite. Backup flow identifies ESP32-S3 Flash capacity and MAC, reads exactly 16 MiB, rejects short reads, creates an atomic image/manifest pair, and records SHA-256. Verification checks schema, exact image size, manifest/image filename binding, MAC format, timestamp, metadata bounds, and SHA-256. Restore requires explicit confirmation, a matching full-backup manifest/hash, exact Flash capacity, and matching device MAC before issuing a write command.
- Existing RADIO RESCUE tests cover short reads, USB disconnect without publishing a partial image, modified/corrupt backup rejection, restore confirmation, capacity mismatch, MAC mismatch, partition-table validation, timeout and fail-closed install. Existing CI package/smoke tests passed (run `52847830238`). The backup path performs one device read and hashes the resulting file; it does not independently repeat the device read for a second-read consistency comparison. The Python restore path also does not perform a separate post-write full read; do not claim physical read-back or restore acceptance. These remain explicit hardware/recovery acceptance gaps.
- Existing AMIR BOOT HUB backup GUI Windows package run `52847830349` also passed on the same tool-source commit. This is Windows host packaging evidence only.
- Corrected a duplicate sentence and refreshed stale validation details in `AMIR_EDITION.md`; the document now points to the integrated receiver source baseline `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754` and its passing native/unit and three-profile build run `52825687754`, plus the BOOT HUB and RADIO RESCUE CI run IDs. This is a documentation-only correction.
- No tool implementation, firmware, hardware, partition, flash, or eFuse was changed. No new tests were created or run.


## Management phase handoff (2026-12-31)

- Management review closed at the decision threshold. Final readiness and owner-decision summary is in `PROJECT_STATE.md`; actionable open gates remain in `TASKS.md`.
- The next action is intentionally owner-controlled: choose which of AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE should continue and which should be paused. Do not start feature development, enable branch protection, merge branches, compile firmware, or perform device operations until the owner gives the next direction/approval.
- Last source-bearing CI evidence is unchanged from the exact commit/run pairs documented above. The latest documentation-only changes have no push workflow runs.


## Final verified handoff (2026-12-31)

- Branch: `amir-boot-hub`.
- Verified final HEAD before this handoff update: `eb46774f2083bdde9275642e9be287a5c3c7a574`.
- Project Continuity Check run `53007573004`: success; `continuity` job and `Validate continuity records` step passed. https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53007573004
- Lint Codebase run `53007573025`: success; `lint` job and `Prek` step passed. https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53007573025
- This corrects earlier handoff text saying the latest documentation-only commit had no push runs. That statement is stale and superseded.
- Management phase is closed for owner prioritization, not for technical product completion. See `PROJECT_STATE.md` for project readiness and `TASKS.md` for outstanding hardware/owner gates.
- No source code, workflows, branches, branch protection, partition tables, trust keys, hardware, flash, or eFuses were changed in the final reconciliation. No firmware compile or new unit test was run.
- Owner action: choose which of AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE should continue and which should pause. Until then, do not start feature development or device operations.


## Authoritative live handoff (2026-12-31, supersedes earlier final handoff)

- Branch: `amir-boot-hub`
- Verified live HEAD: `005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568`
- Commit URL: https://github.com/Apr1987/-ats-mini-amir-edition/commit/005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568
- Project Continuity Check run `53009024013`: success on this exact HEAD. The `continuity` job and `Validate continuity records` step completed successfully. https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53009024013
- Lint Codebase run `53009024036`: success on this exact HEAD. The `lint` job and `Prek` step completed successfully. https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53009024036

### What this evidence proves

The latest continuity documents pass their structural validator and the repository lint workflow passes on this exact HEAD. It does not prove firmware compilation, functional regression of all three projects, cryptographic production readiness, or physical-device recovery.

### Current next actions

1. Wait for the owner to select which of AMIR EDITION, AMIR BOOT HUB and AMIR RADIO RESCUE continue and which pause. Do not start feature development before that choice.
2. Keep branch-protection and merge-policy changes owner-controlled.
3. Preserve the outstanding project-specific hardware, trust and recovery gates in `TASKS.md`.
4. Treat historical branch review as targeted, not exhaustive. No bulk merge, cherry-pick, branch deletion or rewrite is recommended.
5. At the start of every future project session, verify the live branch HEAD and read `PROJECT_STATE.md`, `TASKS.md` and this handoff before acting.

No source code, workflow, branch topology, protection setting, partition table, production trust key, hardware, flash or eFuse was changed in this reconciliation. No firmware compile or new tests were run.


## Post-reconciliation documentation commit chain

The live branch advanced through documentation-only commits to `005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568`. The two successful CI runs `53009024013` and `53009024036` were triggered by and completed on this exact final HEAD. No firmware or tool source was changed in these commits.


## Comprehensive management reconciliation handoff (2026-12-31)

The management pass re-read the three continuity records, AMIR_EDITION.md, AMIR_BOOT_HUB.md, BOOT_HUB_TOOLS.md, README.md, AGENTS.md and the active GitHub Actions workflows.

Verified and corrected:
- The stale RADIO RESCUE CI reference in AMIR_EDITION.md now points to run `52847830238`, whose Windows portable x64 package and smoke-test job passed on the recorded RADIO RESCUE tool-source commit.
- BOOT_HUB_TOOLS.md was rewritten to distinguish current implemented RADIO RESCUE scope from aspirational general-purpose flasher/browser functions. It now records that the current backup performs one device read and the Python restore path lacks independent full-image post-write readback.
- PROJECT_STATE.md now contains a cross-project dependency/boundary map and explicit owner/evidence gates.
- TASKS.md records this management pass and leaves exhaustive historical blob review and physical acceptance open rather than falsely marking them complete.
- The latest prior push-triggered checks were verified in full: Project Continuity Check run `53009024013` and Lint Codebase run `53009024036`, both successful on commit `005e1d9e7c7ac0c0c5a4c15787fbfd7101e36568`. These are continuity/lint checks, not firmware or hardware acceptance.

Important boundary:
- The subsequent documentation commits in this comprehensive pass are later than `005e1d9e...`; no CI result is claimed for a later HEAD until it is explicitly retrieved.
- The six large historical branch trees previously compared have no historical-only paths, but all changed blobs have not been reviewed line-by-line. Do not describe the historical review as exhaustive.
- No source code, workflow, branch topology, branch protection, partition table, production trust key, hardware, flash or eFuse was changed. No firmware compilation or new test was run.
- Physical receiver, BOOT HUB and RADIO RESCUE acceptance remain open. Owner approval remains necessary for project priority, branch protection, trust provisioning and device operations.

Next-session protocol: verify the live `amir-boot-hub` HEAD first, then read PROJECT_STATE.md, TASKS.md and SESSION_HANDOFF.md. Use exact commit/run pairs and never infer CI or hardware acceptance from a later documentation snapshot.


## Historical branch semantic audit handoff (2026-12-31)

Audit baseline was `b2a61a75e6d11b8b39a4418e701b7097b70b1b34` on `amir-boot-hub`. All 19 other branch trees were retrieved without truncation and compared. The detailed branch counts, path-only exceptions and semantic findings are in the final section of PROJECT_STATE.md.

Key conclusions:
- The current BOOT HUB branch is more defensive than the older catalog-display / next-batch / hybrid branches in registry conflict handling, uncertain commit handling, installer streaming verification, catalog cancellation cleanup, boot policy and OTA0 capacity auditing. Do not cherry-pick old BOOT HUB code.
- Receiver changes in Draw/EIBI/OTA/Scan/Web and PersianText are present in current code with later safety refinements.
- The hook-link CI assertion from the historical hook-guard branch is present in the current build script.
- The Windows BOOT HUB project-image Backup GUI is already integrated. Run `52847830349` passed the standalone Windows package and smoke test on tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`.
- The only substantive branch-only feature candidate is SAML/SAMU synchronous AM from commit `218b01c2e1aea38ede39160c032ba38e137fb0a9`; no test or physical acceptance evidence accompanied it.
- The legacy EEPROM branch must not be transplanted; its binary-write function can read beyond a short input buffer.
- No code, workflow, partition, hardware, flash, eFuse or branch-policy changes were made. No firmware build or new tests were run.

Audit limitation: historical test inventories and relevant test cases were compared, and current design documents were checked for superseding corrections; this is not a claim that every historical prose-only line in every archived document was independently revalidated. Before any SAML/SAMU port, perform a separate design and acceptance review rather than cherry-picking the historical commit.
