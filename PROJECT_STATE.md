# Project Continuity State

Canonical current-state record for AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE. This file is authoritative for project boundaries, verified status, dependencies, and release blockers. Historical snapshots are retained in Git history; do not append competing live snapshots here.

## Latest verified repository snapshot

- Integrated branch: `amir-boot-hub`
- Verified HEAD: `cddf8531aa4cfd4f10cd1fd9340ccc77b632871a` (2026-12-31).
- Exact-HEAD Project Continuity Check: run [53015743074](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53015743074), success.
- Exact-HEAD Lint Codebase: run [53015743723](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53015743723), success.
- These two runs validate continuity-document structure and repository lint. They do not compile firmware, run the full project test/build workflows, package RADIO RESCUE, or establish hardware acceptance.
- The latest commit changes documentation only. The receiver, BOOT HUB ESP-IDF, and Windows package workflows are path-filtered and did not run for this documentation-only commit.
- The three canonical management files were fetched at this HEAD. Their blob IDs are recorded in the session handoff after the latest update.

## Project evidence matrix

| Project | Source state | CI / host evidence | Hardware acceptance | Release status |
|---|---|---|---|---|
| AMIR EDITION | Receiver features and supporting source are present; targeted source review completed. | Existing receiver run `52825687754` is tied to source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`, not this HEAD. Exact-HEAD checks above are docs/lint only. | Not accepted; scanner, history persistence/wear, antenna comparisons and physical UI/RF checks remain. | Not release-ready on the evidence reviewed. |
| AMIR BOOT HUB | ESP-IDF manager, catalogue, installer, registry, boot policy and host UI/policy layers are present; security/recovery source review completed. | Existing BOOT HUB run `52825687650` is tied to source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`. Exact-HEAD checks above are docs/lint only. | Not accepted; production trust, partition migration, rollback, USB and fault/recovery tests remain. | Not release-ready; direct execution remains disabled. |
| AMIR RADIO RESCUE | Windows GUI/CLI and full-flash backup/verify/restore code are present; targeted source review completed. | Existing Windows package run `52847830238` and project-image Backup GUI run `52847830349` are tied to tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`. No exact-current-tool revision package evidence was found in this audit. | Not accepted; independent backup consistency, post-write verification and controlled physical recovery remain. | Host/CI evidence only, not recovery-proven. |

## Repository identity

- Repository: `Apr1987/-ats-mini-amir-edition`
- Active integration branch: `amir-boot-hub`
- The live branch HEAD and latest workflow evidence are recorded in [SESSION_HANDOFF.md](SESSION_HANDOFF.md). Do not treat a historical CI run as validation of a later source revision.

## Projects and source-of-truth documents

| Project | Product boundary | Primary source | Main validation |
|---|---|---|---|
| AMIR EDITION | ATS Mini receiver firmware and its user-facing receiver features | `ats-mini/`, [AMIR_EDITION.md](AMIR_EDITION.md) | `.github/workflows/build.yml` |
| AMIR BOOT HUB | Separate ESP-IDF firmware manager, catalogue, installer, boot policy and recovery UI | `firmware/boot-hub/`, [AMIR_BOOT_HUB.md](AMIR_BOOT_HUB.md) | `.github/workflows/boot-hub-ci.yml` |
| AMIR RADIO RESCUE | Windows host-side full-flash rescue utility plus separate BOOT HUB project-image backup tools | `tools/boot-hub/`, [BOOT_HUB_TOOLS.md](BOOT_HUB_TOOLS.md) | `.github/workflows/build-radio-rescue-windows.yml`, `.github/workflows/build-boot-hub-backup-windows.yml` |

These are coordinated projects, not one deployable binary. A passing workflow for one project does not establish readiness of another.

## Verified implementation and validation

### AMIR EDITION

- Receiver source contains Smart Spectrum, cooperative Smart Scanner, Reception History, DX/schedule correlation, Smart Antenna Assistant, bilingual Learning Mode, keyboard/localization and modern interface work as described in [AMIR_EDITION.md](AMIR_EDITION.md).
- Existing Build Firmware run `52825687754` passed native unit tests and OSPI, QSPI, and LilyGO T-Embed build profiles on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`.
- That CI evidence is historical and source-commit-specific. It does not prove the later documentation-only HEAD was compiled.
- Physical LCD/RTL/font, RF/scanner tuning and restoration, Reception History persistence/wear, and antenna-comparison workflows remain unaccepted.

### AMIR BOOT HUB

- The separate ESP-IDF 5.5.6 manager, catalogue validation, project registry, staged installer, boot policy, backup/restore coordination and host-testable UI/policy layers exist in source.
- Existing BOOT HUB CI run `52825687650` passed partition audit and ESP-IDF OSPI/QSPI/rollback profiles on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754`.
- Catalogue signing uses RSA-3072-or-stronger with SHA-256 and PKCS#1 v1.5. Production trust-root provisioning and tamper-negative release acceptance remain open.
- Direct execution remains disabled. The current receiver partition table remains the existing 8 MiB layout. Physical 16 MiB flash capacity does not authorize repartitioning.
- Production trust provisioning, signed execution policy, partition/migration approval, rollback and physical recovery/fault acceptance remain blockers.

### AMIR RADIO RESCUE

- Windows portable RADIO RESCUE package and smoke tests passed in run `52847830238` on tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`.
- The separate BOOT HUB project-image Backup GUI package and smoke tests passed in run `52847830349` on the same recorded tool-source commit.
- RADIO RESCUE reads an exact 16 MiB image, rejects short reads, publishes image/manifest atomically, records SHA-256 and device MAC, verifies manifest/image integrity, and requires explicit confirmation plus matching capacity and MAC before full restore.
- Current full-flash backup performs one device read; it has no independent second-read consistency check. Restore has no separate post-write full-image read-back. These are implementation/acceptance gaps, not merely missing documentation.
- Project-image USB backup/restore is a separate BOOT HUB protocol and is not full-flash recovery.
- Physical USB stability, interruption/power-loss behavior, read consistency, controlled restore and boot/recovery verification remain open.

## Cross-project dependencies and boundaries

1. **Receiver firmware to BOOT HUB:** BOOT HUB CI runs the standalone ATS Mini test suite and audits the receiver's active partition table. BOOT HUB source reuses selected receiver/display assets where documented, but it is a separate ESP-IDF application and must retain its own boot, trust and recovery boundaries.
2. **BOOT HUB to RADIO RESCUE:** BOOT HUB project-image backup uses the version-1 USB Serial/JTAG protocol implemented by `firmware/boot-hub/main/usb_backup_service.cpp` and `tools/boot-hub/usb_backup_protocol.py` / `usb_backup_client.py`. The host client and firmware endpoint must keep framing, sequence, length and CRC contracts compatible.
3. **Full-flash rescue vs project-image backup:** RADIO RESCUE full-flash backup/restore uses the ROM serial downloader and esptool. BOOT HUB project-image backup transfers only a selected project image. Neither is a substitute for the other.
4. **Shared hardware constraints:** ATS Mini V4 is ESP32-S3-WROOM-1 N16R8 with 16 MiB physical flash and 8 MiB PSRAM. The receiver's active partition table still describes the existing 8 MiB layout. Do not infer that the upper flash region is free or approved for use.
5. **Shared release gate:** no image is installable merely because source exists or CI passes. Exact board/profile, trusted metadata, artifact identity, partition geometry, verified full-flash backup and tested recovery must be considered together before device writes.

## Historical branch audit outcome

- 20 live branches were inventoried; all 19 non-integration branches were compared with `amir-boot-hub`. Recursive tree responses were complete. No bulk merge or cherry-pick was justified.
- Targeted semantic review covered BOOT HUB registry/catalogue/installer/boot-policy/partition/storage/USB differences and receiver Draw/EIBI/OTA/Scan/Web/PersianText differences. Current reviewed code was generally more defensive or more complete.
- The historical EEPROM implementation is incompatible with current Preferences/NVS and contains a short-input bounds hazard; do not transplant it.
- The historical streaming PersianText branch is not a safe whole-file replacement. Current source already contains a low-stack path behind `AMIR_PERSIAN_TEXT_LOW_STACK`; receiver enablement remains an optional review item.
- The historical SAML/SAMU branch contains synchronous-AM modes absent from current receiver mode definitions. It requires a separate storage migration, mode/index audit, DSP patch lifecycle design and SI4732 hardware acceptance. Do not cherry-pick it.
- The historical hook CI guard is already represented in current BOOT HUB CI.
- This was a targeted semantic audit, not a line-by-line review of every changed prose or source blob in every divergent branch. No historical branch integration is proposed.

## Non-negotiable operating constraints

- At the recorded inventory: 20 branches, zero open PRs, and all branches reported `protected=false`. Detailed protection configuration was not readable through the available GitHub permission. No branch protection or merge policy was changed.
- Do not merge, rebase, reset, delete or retarget branches without explicit owner approval.
- Do not compile firmware unless explicitly requested.
- Do not create new unit tests unless explicitly requested.
- Never flash, erase, repartition, write eFuses or modify hardware without explicit authorization.
- Reuse existing code and tests before proposing parallel implementations.
- Keep source-present, CI-validated, and hardware-accepted claims separate.

## BOOT HUB security and recovery source audit

Reviewed on 2026-12-31 against branch `amir-boot-hub`, HEAD `2c9a21f9c442684f476903535d74fcf6598851e8`. This is a source review only; no firmware was built or executed in this pass.

### Positive controls confirmed in source

- Catalog refresh accepts bounded HTTPS responses only, disables automatic redirects, requires HTTP 200 and complete body receipt, fetches a detached signature, and cancels/clears failed or abandoned transfers.
- The decoder rejects malformed/deep JSON, duplicate or unknown keys, invalid field types/ranges, invalid URLs and inconsistent asset declarations. Catalog signature verification uses SHA-256 and RSA public keys of at least 3072 bits.
- Catalog sequence acceptance is stored in a dedicated `nvs` namespace, validates the versioned record and CRC, rejects lower sequences and same-sequence/different-digest equivocation, commits and reads the value back. NVS errors fail closed; the implementation does not auto-erase/reformat NVS.
- Package installation validates manifest bounds, streams and hashes the package, writes in bounded chunks, verifies flash read-back, then publishes the redundant registry record. Failed or uncertain commits retain extents conservatively.
- Registry banks use CRC, sequence comparison, duplicate-ID and overlapping-extent checks. A read error on either bank prevents reconstructing allocator state from only the readable bank. A non-erased pool with no valid bank is treated as corruption, not as an empty first-install pool.
- Boot journal uses two erase sectors, validates exact partition identity/geometry, preserves the previous record while writing the alternate sector, and reads back committed records.
- The bootloader Direct selector independently checks the project image with ESP-IDF image verification, exact image length and SHA-256 against the registry before committing RUNNING and attempting handoff. Preflight failures decline the project and continue to manager selection.
- Manager OTA rollback confirmation is delayed until after the runtime has stepped and the USB endpoint start has been attempted. If confirmation fails, the manager restarts to allow rollback.

### Security boundaries and unresolved risks

- **Catalog anti-rollback is not hardware anti-rollback.** It protects only while the accepted NVS record and trust root remain intact. Full-flash restore, NVS erase/replacement or trust-root replacement can roll back this state. No eFuse or hardware monotonic counter is implemented.
- **Catalog signing is not executable-image signing.** A signed catalog authenticates package digest and metadata. Direct execution separately requires ESP-IDF RSA signed-app verification at update and boot. The production app-signing trust key and exact generated production bootloader configuration are not provisioned or verified.
- **Signed-app verification without hardware Secure Boot does not protect the bootloader against physical replacement.** The current Direct prototype therefore does not claim resistance to a physical attacker able to rewrite flash/boot chain.
- Direct execution is disabled by default. The dedicated CI profile turns on the selector code only for compilation while deliberately leaving the RSA signed-app gates closed. This is code/build evidence, not execution or hardware acceptance.
- The primary OSPI/QSPI profiles use the existing `ats-mini/partitions.csv`, which has no BOOT HUB `bootctl` or `project_pool` partitions. The candidate 8 MiB and 16 MiB maps are explicitly experimental. The 16 MiB candidate relocates LittleFS/settings/coredump and needs a verified migration plan; physical 16 MiB capacity alone is not approval to use it.
- The bootloader selector and redundant journal have not been validated with physical power cuts, corrupted flash, invalid signatures, failed image load or recovery tests on a sacrificial unit.
- The source-level selector path is compile-checked in CI, but there is no proof here that a production-signed image, production public-key digest, generated bootloader sdkconfig and real board all match.
- Project-image USB backup is not full-flash recovery. It exports one installed project image and restores only when a matching currently trusted signed-catalog release exists. It excludes partition table, NVS, OTA metadata, settings, LittleFS and coredump.

### Required release gates

1. Owner-approved production key ceremony: independently verify and record the catalog public-key fingerprint; separately define/provision the ESP signed-app trust root. Keep private keys offline.
2. Inspect exact production-generated bootloader and app sdkconfig/map/artifacts and prove RSA signed-on-boot and signed-on-update are enabled with the intended trust key. CI compile-only configuration is insufficient.
3. Select and approve a board-matched partition map. Preserve the active receiver map until migration, complete backup, migration of LittleFS/settings/coredump, and recovery procedure are independently verified.
4. On a sacrificial device, test valid and invalid signed images, digest mismatch, journal erase/write interruption, reset at each handoff boundary, manager OTA rollback, repeated project faults and recovery to manager.
5. Capture verified full-flash backup and demonstrate full restore before any production partition or boot-chain write.

## RADIO RESCUE implementation and validation audit

Reviewed on 2026-12-31 against branch `amir-boot-hub`, HEAD `0d2102c44f59c1a4886ede448697beeb27864098`. This is a source and workflow review only; no test suite, build, device operation or restore was executed in this pass.

### Source controls confirmed

- `diagnose()` requires the detected physical Flash capacity to be exactly 16 MiB and reads the ESP32-S3 base MAC before backup or restore.
- Backup reads the full 16 MiB range, rejects short output, hashes the resulting file, and atomically publishes the image and schema-2 manifest. If manifest publication fails after image publication, the image is removed.
- Verification bounds the manifest to 16 KiB, requires an exact schema and metadata fields, validates UTC timestamp, image filename, exact image size, MAC format and SHA-256.
- Restore requires an explicit confirmation flag, validates the backup first, then requires matching Flash capacity and device MAC before issuing the full-flash write.
- Partition inspection is read-only against a local image and checks entry magic, optional MD5 marker, alignment, bounds, duplicate labels and overlap.
- BOOT HUB installation is explicitly fail-closed; the CLI refuses it because the active receiver partition map has no approved BOOT HUB layout or validated recovery release.
- Temporary files and partial backup outputs are cleaned up on read, disconnect or publication failures.

### Existing test and workflow scope

- The existing Python suite contains 21 test methods covering backup publication, short reads, USB disconnect cleanup, manifest/hash validation, restore confirmation, capacity/MAC rejection, partition-table validation, timeout/error reporting and the BOOT HUB install guard.
- These are host-side tests with mocked esptool/device operations. They do not establish physical USB reliability, actual flash read consistency, successful physical writes or post-restore boot.
- The Windows workflow uses Python 3.11 x64, runs compileall and the existing unittest suite, builds bundled esptool/CLI/GUI executables, and smoke-tests the packaged executables plus fail-closed install guard. Its artifact hash file covers the three executables.
- The previously recorded Windows package/smoke run `52847830238` belongs to tool-source commit `a20ccf46ea0e20abf0691b8d3d6236fca0118fa2`. The latest HEAD `0d2102c...` has successful documentation continuity and lint checks, but no RADIO RESCUE Windows package run was found for that exact HEAD. Documentation-only changes do not trigger the Windows workflow's path filter.

### Remaining technical gaps

1. Backup performs one full-flash read only. A second independent read could detect unstable captures, but only if the device is held in a stable ROM-loader state and the method accounts for flash contents that may legitimately change between reads. This needs a design decision and physical evidence.
2. Restore returns after esptool reports command success. It does not independently read the full flash back and compare it with the source image. A post-write verification strategy must account for ROM-loader readback reliability, time, USB interruption and failure reporting before controlled restore is considered accepted.
3. Existing host tests mock device operations. Physical validation on a sacrificial, device-matched unit is still required for exact backup, disconnect/power interruption, controlled restore and post-restore boot/recovery.
4. The tool's current safety gates do not constitute a recovery guarantee. Keep the product labelled host/CI-validated, not hardware recovery-proven, until these gates pass.

## AMIR EDITION and BOOT HUB evidence-boundary audit

Reviewed 2026-12-31 against the integrated branch. This pass inspected the AMIR EDITION product contract, receiver history implementation and journal codec, existing history/PersianText test sources, the receiver build workflow, BOOT HUB product contract, hardware-entry checklist, ESP-IDF application composition, host-test CMake inventory and BOOT HUB CI workflow. No build or test was executed.

### AMIR EDITION

- The product contract lists Smart Scanner, Reception History, DX analysis/schedule correlation, Smart Antenna Assistant, Learning Mode, keyboard/localization and UI work as source-implemented. This is a repository claim cross-checked against the named source/docs and changelog inventory, not physical acceptance.
- The actual reception-history implementation is `ats-mini/History.cpp` plus `History.h` and `HistoryJournal.h`. It uses a bounded 128-record logical journal, dual checksummed headers, checksummed records, write/read-back verification per record and header, and retains the legacy v1 file during migration.
- The existing `TestHistoryJournal.cpp` exercises the journal codec/metadata helpers. It does not execute the LittleFS-backed `History.cpp` migration, file I/O, interrupted-write or flash-wear behavior. Those remain hardware/integration acceptance items.
- The receiver build workflow `.github/workflows/build.yml` runs `make -C ats-mini test` before compiling three profiles (OSPI, QSPI and LilyGO T-Embed). Its path filters include `ats-mini/**`, relevant changelog and selected docs/workflow paths. The workflow's compile profiles set FlashSize=8M; this is the configured receiver image/partition profile and must not be represented as proof that the physical chip is 8 MiB. The separately recorded read-only hardware probe reports 16 MiB physical flash.
- Existing build run `52825687754` is evidence for the exact earlier source commit recorded in TASKS, not a new validation of the current integrated HEAD. Documentation-only commits do not rerun the receiver build workflow.
- Hardware gates remain: scanner cancel/resume and audio restoration; history persistence/interrupted-write behavior and flash wear; antenna assistant controlled comparison; LCD/RTL/font fit and UI responsiveness. Do not infer completion from source presence.

### AMIR BOOT HUB

- The ESP-IDF CI workflow runs Python/host tests, partition audits, receiver tests, host UI/policy tests and OSPI/QSPI/rollback builds. These are software/CI gates, not device acceptance.
- The host-test CMake target compiles shared policy/UI components and the host model. It does not exercise all ESP-IDF hardware adapters against real flash, USB, panel, encoder, Wi-Fi or bootloader behavior.
- The application composition confirms session-only Wi-Fi credential storage, a project backup interface wired to an unavailable implementation, and a separate USB Serial/JTAG project-image endpoint. That endpoint is not full-flash recovery.
- The hardware entry checklist explicitly says staged execution is host-only and not part of the current device layout; direct execution remains disabled by default; project lifecycle trial/health/rollback is not closed; project-image USB transfer is not physical-validated.
- The same checklist is the controlling source for the first hardware session and must be followed before any write test. The receiver's existing partition table remains unchanged.

### Cross-project evidence classification

- Source implemented: feature code and adapters exist in the repository.
- Host-tested: the exact named host tests ran in a recorded CI job. A test source file existing is not itself a passed test.
- CI build-validated: the exact source commit passed the relevant workflow/profile. Historical run evidence does not transfer automatically to later source commits.
- Hardware-accepted: requires recorded physical-device evidence. No new hardware acceptance was performed in this pass.
- Release-ready: not inferred from the above; all project-specific trust, packaging, recovery and hardware gates must be satisfied.

## Current owner decisions and blockers

| Item | Current state | Required next evidence / decision |
|---|---|---|
| Project priority | Owner decision pending | Owner selects which of the three projects continues or pauses |
| Branch protection / merge policy | Owner decision pending | Explicit approval before any setting change |
| Receiver hardware acceptance | Open | Physical LCD/RF/persistence/antenna workflow evidence |
| BOOT HUB production trust | Open | Reviewed public-key fingerprint and approved provisioning; tamper-negative evidence |
| BOOT HUB partition and recovery | Open | Approved layout/migration plan, verified backup, fault and recovery evidence |
| RADIO RESCUE read consistency | Open | Defined repeat-read method and evidence on a test unit |
| RADIO RESCUE restore verification | Open | Separately reviewed post-write verification and controlled restore evidence |
| SAML/SAMU | Optional feature candidate, not approved | Design proposal and explicit owner approval before implementation |
| PersianText low-stack receiver enablement | Optional optimization candidate | Existing-test/output/stack-equivalence review and explicit approval before changing build flags |

## Session protocol

At session start, verify the live branch HEAD and read this file, [TASKS.md](TASKS.md), and [SESSION_HANDOFF.md](SESSION_HANDOFF.md). Select a bounded task from the task register. At session end, update only facts supported by exact source, commit, CI or hardware evidence. Do not append a competing current-state snapshot; revise this canonical record and retain history in Git.
