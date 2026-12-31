# Project Continuity State

Canonical current-state record for AMIR EDITION, AMIR BOOT HUB, and AMIR RADIO RESCUE. This file is authoritative for project boundaries, verified status, dependencies, and release blockers. Historical snapshots are retained in Git history; do not append competing live snapshots here.

## Repository identity

- Repository: `Apr1987/-ats-mini-amir-edition`
- Active integration branch: `amir-boot-hub`
- Current verified revision is recorded below.

- Repository: `Apr1987/-ats-mini-amir-edition`
- Integration branch: `amir-boot-hub`
- Verified HEAD (2026-12-31): `dc7ddf6d7ab3d06410a15e644b67319acebf77b7`
- Commit: https://github.com/Apr1987/-ats-mini-amir-edition/commit/dc7ddf6d7ab3d06410a15e644b67319acebf77b7
- Project Continuity Check run `53010868440`: success on this exact HEAD.
- Lint Codebase run `53010868901`: success on this exact HEAD.
- These two workflows validate continuity records and repository lint. They are not firmware builds, full functional regression, or hardware acceptance.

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
