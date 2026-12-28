# Related ATS Mini Projects Research

**Review date:** 2026-12-28  
**Target branch:** `boot-hub-shared-record-selection`  
**Target baseline:** `34f22fc18e737704ef5dd7fa86a09c6bc3a8629b`  
**Scope:** Public ATS Mini / ESP32-SI4732 projects with potential relevance to AMIR BOOT HUB, firmware installation, OTA, boot selection, recovery, storage, and ESP-IDF migration.

This is a source-level research note. It does not authorize hardware writes, bootloader replacement, partition migration, or reuse of a foreign partition map.

## Executive findings

1. The most relevant external project is **GNBD ATS Mini DualBoot Firmware Manager (DBFM)**. It contains a real recovery-first boot chain, a custom ESP-IDF bootloader patch, two application slots, image validation, partition management, and settings isolation. It is an architectural reference, not a drop-in implementation.
2. DBFM's main layout targets **16 MB N16R8** hardware. Its separate 8 MB Boot Manager Lite layout is materially different from this repository's current 8 MB receiver layout. The Lite project deliberately has no in-device OTA/web update, and the repository changelog marks its N8R2 hardware validation as incomplete. Neither partition map is safe to copy.
3. DBFM's bootloader strategy is different from the current AMIR BOOT HUB design. DBFM patches the stock selector to force a recovery app in OTA slot 2 except for a one-shot image in state NEW. AMIR BOOT HUB is evaluating a stable Factory manager plus exactly one OTA app slot, with a journal-controlled hand-off. These strategies must not be mixed casually.
4. The upstream ATS Mini firmware already has a mature application OTA implementation. It validates a small image metadata prefix (generation and OSPI/QSPI/LilyGO variant) before starting the write, uses the Arduino `Update` API, bounds transfer buffers, supports cancellation, and checks image size. This is useful as a compatibility and UX reference, but it updates the receiver firmware rather than managing independent projects.
5. ATS Nano is intentionally a minimal educational starting point. ATS Neo is an ESP-IDF/CMake port of the receiver firmware. Both are useful for understanding radio firmware structure, but neither is evidence of a reusable multi-project boot manager.
6. No external code has been copied into this branch as a result of this review. Existing AMIR BOOT HUB record codec, fixed journal, policy, and transaction model remain the authoritative implementation.

## Projects reviewed

### 1. Official ATS Mini firmware

- Repository: https://github.com/esp32-si4732/ats-mini
- Documentation: https://esp32-si4732.github.io/ats-mini/
- License: MIT.
- Current build profiles pin Arduino-ESP32 3.3.13, SI4735 2.1.8, LovyanGFX 1.3.0, Async TCP 3.6.1, and ESP Async WebServer 3.12.1. OSPI and QSPI profiles differ in PSRAM configuration.

**Relevant source:** `ats-mini/Ota.cpp`.

Observed design points:
- A fixed OTA metadata structure is embedded in the application image at a compile-time checked offset.
- The receiver accumulates only the image prefix before opening the flash update. It checks metadata magic, format, firmware generation, and hardware/PSRAM variant before calling `Update.begin()`.
- Transfer size is bounded against the declared image size. Download uses a 1 KiB PSRAM buffer and explicit timeouts.
- Update state, cancellation, incomplete transfer, and write failures are handled explicitly.
- The update is still a normal receiver-firmware OTA operation. It does not implement a project registry, recovery-first manager, or independent boot policy.

**Reuse decision:** Reuse the *principles* of early compatibility validation, explicit image identity, bounded streaming, cancellation, and fail-before-write. Do not copy its Arduino `Update` implementation into the ESP-IDF bootloader. The manager-side staging path should continue to use ESP-IDF OTA APIs and a separately specified project-image envelope.

### 2. GNBD ATS Mini DualBoot Firmware Manager (DBFM)

- Repository: https://github.com/GNBD/ats-mini-dualboot
- Main documentation: https://github.com/GNBD/ats-mini-dualboot/blob/main/README.md
- Source files inspected: `bootloader.patch`, `bootloader.md`, `04_boot.h`, `06_update.h`, `07_storage.h`, `14_partition.h`, `15_backup.h`, and the 8 MB Lite partition table.
- The application source identifies itself as MIT. Its custom second-stage bootloader is an ESP-IDF derivative distributed under Apache-2.0 with notices. Any future code-level reuse must preserve the exact upstream notices and review the specific file's license.

**Boot chain:**
- Main DBFM design targets ESP32-S3 N16R8 with 16 MB Flash and 8 MB PSRAM.
- It places a recovery application in OTA slot 2, with app0 and app1 as the two firmware slots.
- Its custom ESP-IDF 5.5.5 patch modifies `bootloader_utility_get_selected_boot_partition()`. Unless the selected OTA record is in state NEW, it redirects boot to recovery slot 2. The recovery then selects an application through `esp_ota_set_boot_partition()` as a one-shot NEW boot.
- The README documents a recovery-first sequence: power-on -> recovery -> selected app.
- This is not the same protocol as the AMIR BOOT HUB hook design, and the patch is for ESP-IDF 5.5.5, not this repository's pinned ESP-IDF 5.5.6.

**Partition layouts:**
- Main 16 MB layout: app0 at `0x010000`, app1 at `0x390000`, recovery at `0x860000`, plus dedicated filesystem and separate settings regions. It also has two partition-table environments for per-slot settings isolation.
- Separate 8 MB Lite layout: app0 at `0x010000`, app1 at `0x290000`, recovery at `0x660000`, LittleFS at `0x6D0000`, settings at `0x7C0000`, and coredump at `0x7D0000`. It is explicitly labelled for N8R2 / 8 MB only. The Lite changelog says it was not yet hardware-tested; it has no web server or internal OTA/self-update.
- Neither layout matches this repository's receiver table. Our receiver table currently has app0 at `0x10000` (3 MiB), app1 at `0x310000` (3 MiB), LittleFS at `0x610000`, settings at `0x7E0000`, and coredump at `0x7F0000`. The current BOOT HUB CI artifact is a separate Factory-only 8 MB image with no OTA app partitions.

**Image update path:**
- DBFM validates the ESP image header, segment chain, app descriptor, and appended SHA-256 before touching the target slot.
- It refuses to flash the currently running slot.
- It recognizes some merged full-flash images and extracts the app image portion rather than blindly writing the full image into an app partition.
- It performs a staged transfer with progress and keeps downloaded cache files after failed writes so an update can be retried.

**Storage and partition handling:**
- DBFM's DES feature rewrites the partition table to retarget the `settings` partition between two NVS regions. It recalculates and verifies the table MD5 and keeps a backup table.
- The source contains direct raw-flash operations, partition resize/repair, NVS erasure, filesystem upgrade guards, and settings backup/restore.
- These operations are tightly coupled to DBFM's exact partition layout and recovery model. They are not safe generic helpers.

**Reuse decision:** This is the highest-value external architecture reference. Study its recovery-first handoff, image validation, failure UX, and update transaction ordering. Do not import its custom bootloader patch, partition tables, raw-flash partition manager, DES NVS switching, or destructive storage tools into AMIR BOOT HUB. The current one-OTA-slot + Factory-manager design deliberately avoids DBFM's two-app-plus-recovery layout and stock multi-OTA fallback hazards.

### 3. Diamond Dual Boot and Offline Maintenance Tool

- Firmware/release repository: https://github.com/khanfar/diamond-radio-ats-mini
- Maintenance-tool/release repository: https://github.com/khanfar/diamond-radio-ats-mini-offline-tool
- Latest public maintenance release reviewed: v1.1.2, bundling Diamond Dual Boot v2.4.
- The release repository contains binaries, checksums, release information, and legal notices, not the manager source. The notices identify DiamondMiniBoot, its partition layouts, and its ESP-IDF bootloader patch as MIT-licensed. The Windows maintenance application is distributed as freeware with private Diamond-specific source.

**Observed capabilities from the published release documentation:**
- Detects ESP32-S3 and actual 8 MB / 16 MB Flash capacity.
- Provides complete Flash backup and restore, slot-specific firmware installation, slot erase, and guarded full-flash operations.
- Can extract the active OTA application from a full backup, with an explicit A/B source selector when both images are valid.
- Performs post-write MD5 verification.
- Dual Boot v2.4 provides a slot-preserving OTA path for Diamond Radio and a dedicated `PUBLIC ATS MINI - SAFE OTA` path. It selects the destination slot, verifies the downloaded release, and checks that the other slot remains unchanged.
- The documentation explicitly warns that the ordinary PUBLIC ATS MINI in-firmware updater writes the *opposite* slot. In a dual-boot setup, that can overwrite the other firmware. The manager cannot intercept that write; users must update PUBLIC ATS MINI through the manager's safe path and select the slot where it currently runs.
- The main Diamond Radio project describes its manager-first second-stage bootloader as built from ESP-IDF 5.5.5 with a custom patch.

**Reuse decision:** The slot-preserving update contract, actual flash-capacity detection, full-image backup/restore discipline, and post-write verification are valuable requirements to carry into our threat/failure analysis. However, the source is not published in the reviewed repositories, so no implementation can be inspected or transplanted. Do not treat its 8 MB/16 MB binary images as evidence that its partition layout matches our receiver table. Do not combine its manager-first bootloader strategy with DBFM's recovery-first strategy or the AMIR one-OTA-slot design.

### 4. ATS Nano

- Repository: https://github.com/esp32-si4732/ats-nano
- License/usage statement: the README says the material is educational and may be used freely.
- It provides a clean short sketch, detailed English/Russian commented variants, a very small variant, and an HTML configurator.

**Reuse decision:** Good reference for minimal SI4732 receiver initialization and reducing radio-firmware complexity. It contains no boot journal, recovery selection, or multi-project lifecycle code.

### 5. ATS Neo ESP-IDF port

- Repository: https://github.com/fsaev/ats-mini/tree/cmake_port
- The README describes ATS Neo as an ESP-IDF firmware fork of the official ATS Mini project.
- The branch has a component-oriented CMake layout, a dedicated SI473x component, and separated receiver modules under `main/`.

**Reuse decision:** Useful for ESP-IDF component organization, dependency boundaries, and migration examples. It is a receiver firmware port, not a boot manager. Our manager's existing CMake/component design should be compared selectively, not replaced wholesale.

### 6. Other projects surfaced by the ATS Mini project index

The official `awesome-ats-mini` index lists additional receiver forks and tools, including:
- `13HN2709/ats-mini`: V4 firmware fork with Wi-Fi control, frequency entry, VFO A/B, scanning, and memory features.
- `isod89/nova-firmware`: OSPI/QSPI receiver firmware with station lists and web tools.
- `sureshmagnolia/ESP32-SI4732-Radio`: receiver plus internet-radio features.
- `superogira/ats-mini`: browser control and signal charts.
- `kizomanizo/ats-mini-kizito`, `Ho52198/ats-mini-monster`, and others: UI, scan, and memory extensions.

These are mostly receiver feature forks. No boot-control subsystem comparable to DBFM was identified in the index entries reviewed. They may become useful for radio UI/features, but they are not current candidates for the boot-control journal or bootloader.

Index: https://github.com/esp32-si4732/awesome-ats-mini

## Compatibility matrix

| Source | Boot manager | OTA / image checks | ESP-IDF relevance | Direct reuse decision |
|---|---|---|---|---|
| Official ATS Mini | No | Yes; metadata, variant, bounded update | Arduino core on ESP32-S3 | Concepts only |
| GNBD DBFM | Yes; recovery-first | Yes; image structure + SHA-256 | Custom IDF 5.5.5 bootloader | Architecture reference only |
| Diamond Dual Boot | Yes; manager-first | Yes; slot-preserving OTA and post-write verification | Published binary images; source unavailable | Requirements reference only |
| DBFM Lite | Minimal recovery menu | No internal OTA/web update | Custom bootloader, 8 MB target | Do not transplant |
| ATS Nano | No | No manager OTA | Minimal receiver sketch | Educational only |
| ATS Neo | No | Receiver firmware functions | ESP-IDF/CMake port | Build-structure reference |
| Other indexed forks | Generally no | Receiver-specific | Mixed | Feature-specific review only |

## Comparison with current AMIR BOOT HUB

Current AMIR BOOT HUB work already has:
- A fixed-size, heap-free boot record and shared C wire codec.
- A two-copy journal with CRC, sequence ordering, inactive-copy commit, readback validation, and torn-write recovery.
- `BootPolicy` for launchability, previous-run reconciliation, watchdog/panic fault tracking, unhealthy-project handling, and preferred-project selection.
- An application-side `BootControlService` that composes the existing policy and store.
- Host-side transaction models for the one-OTA-app-slot design.

Still not implemented in the production runtime:
- No approved physical journal partition or sector mapping.
- No production `IBootRecordStorage` adapter.
- The manager runtime does not instantiate `BootControlService`.
- The bootloader hook remains read-only and does not mutate OTA metadata or select a project.
- No real project-image installation or handoff has been performed.

The existing design documentation and storage decision remain authoritative. External projects do not override those safety gates.

## Recommended next work

1. Finish validation of the current BootControlService branch and keep PR #3 unmerged.
2. Add host-only image-envelope validation tests for ESP image header, descriptor, image bounds, and a hardware/firmware compatibility marker before defining any production staging adapter.
3. Extend the existing transaction model with interruption points around: journal REQUESTED commit, clearing both OTA-data sectors, writing/validating OTA0 selection, RUNNING commit, and fallback to Factory. Keep the model aligned with pinned ESP-IDF 5.5.6 behavior, not DBFM's patched 5.5.5 selector.
4. Compare the DBFM SHA-256/app-descriptor checks with ESP-IDF's official image verification APIs. Prefer the official API where it already supplies the required validation; avoid duplicate hashing or parser code unless a concrete gap is demonstrated.
5. Keep receiver OTA and BOOT HUB project staging separate. A receiver OTA image, a merged full-flash image, a manager image, and a project app image are different artifact types and must never be treated as interchangeable.
6. Do not choose a journal offset or copy any external partition table until physical flash capacity, backup/restore, NVS occupancy, and recovery have been proven on a sacrificial board.

## Source URLs

- https://github.com/esp32-si4732/ats-mini
- https://github.com/esp32-si4732/ats-nano
- https://github.com/esp32-si4732/awesome-ats-mini
- https://github.com/GNBD/ats-mini-dualboot
- https://github.com/khanfar/diamond-radio-ats-mini
- https://github.com/khanfar/diamond-radio-ats-mini-offline-tool
- https://github.com/fsaev/ats-mini/tree/cmake_port
- https://github.com/13HN2709/ats-mini
- https://github.com/isod89/nova-firmware
- https://github.com/sureshmagnolia/ESP32-SI4732-Radio
