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
5. UnleashedATS demonstrates a source-available recovery path using Espressif's standard TEST-app boot option and a dedicated recovery partition. This is a credible candidate for a manual recovery escape hatch, subject to pin and partition review.
6. Diamond Dual Boot offers 8 MB/16 MB binaries and a slot-preserving OTA workflow, but the reviewed release repository does not publish its manager source. Its documented warning about the stock ATS Mini updater writing the opposite slot is especially relevant.
7. ATS Nano is a minimal educational receiver, while ATS Neo is an ESP-IDF/CMake port. Both help with receiver development, not the boot journal.
8. No external code has been copied into this branch. Existing AMIR BOOT HUB record codec, fixed journal, policy, and transaction model remain authoritative.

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

### 4. UnleashedATS recovery firmware

- Repository: https://github.com/Danucosukosuko/UnleashedATS
- License: MIT.
- This is a receiver-firmware fork, not a general project manager, but it contains a useful recovery design and publicly available source.
- Relevant files inspected: `ats-mini/partitions.csv`, `tools/bootloader/sdkconfig.defaults`, `ats-mini/Recovery.cpp`, `ats-mini/Recovery.h`, `ats-mini/ats-mini.ino`, `ats-mini/Ota.cpp`, and `recovery/recovery.ino`.

**Recovery mechanism:**
- Its 8 MB partition table keeps `nvs` at `0x9000`, `otadata` at `0xE000`, and `settings` at `0x7E0000`, but reduces app0/app1 to 0x260000 bytes each and places a dedicated `app,test` recovery partition at `0x4D0000` with size 0x180000. LittleFS moves to `0x650000`.
- It uses standard ESP-IDF bootloader support: `CONFIG_BOOTLOADER_APP_TEST=y`, GPIO 21, active-low, held for two seconds. The recovery image is a separate Arduino sketch in its own partition.
- The receiver firmware counts panic/watchdog resets using `RTC_NOINIT_ATTR` state. After three such crashes it holds the encoder button GPIO low across a restart, which asks the bootloader to start the TEST recovery app. After 20 seconds of normal runtime it clears the crash counter.
- The crash counter is retained through resets but not through power-off. It is a runtime crash-loop detector, not a persistent project-health journal.
- The recovery app can inspect and start app0/app1, install firmware from browser/GitHub, and provides a recovery web interface. It checks ESP32-S3 image header and optional receiver variant metadata before beginning an OTA write, then uses `esp_ota_begin/write/end` and `esp_ota_set_boot_partition`.
- The receiver firmware enables OTA rollback and calls `esp_ota_mark_app_valid_cancel_rollback()` through `otaConfirmRunning()` during setup. The separate 20-second timer resets the crash-loop counter; it is not the OTA rollback confirmation checkpoint.

**Why this matters:** This is the cleanest source-level example found of using the *stock* ESP-IDF TEST-app facility as a physical-button recovery escape hatch, instead of patching the bootloader's normal OTA selection algorithm. Espressif documents this facility in the pinned ESP-IDF 5.5.6 Kconfig reference and bootloader guide:
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/kconfig-reference.html#config-bootloader-app-test
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-guides/bootloader.html#boot-from-test-firmware

**Reuse decision:** Keep this as a serious candidate for a future *manual recovery entry path* if the final partition design can afford a dedicated TEST app and the physical GPIO is verified. It does not replace the AMIR project journal or manager handoff. Its partition table is not our table: app0/app1 are each 0x260000, whereas the receiver branch currently uses 0x300000 each. Do not copy its offsets or enable its GPIO setting until the full pin/boot configuration and flash map are reviewed. Also do not copy `CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP=y` from its bootloader defaults into the current AMIR boot-chain design.

### 5. ATS Nano

- Repository: https://github.com/esp32-si4732/ats-nano
- License/usage statement: the README says the material is educational and may be used freely.
- It provides a clean short sketch, detailed English/Russian commented variants, a very small variant, and an HTML configurator.

**Reuse decision:** Good reference for minimal SI4732 receiver initialization and reducing radio-firmware complexity. It contains no boot journal, recovery selection, or multi-project lifecycle code.

### 6. ATS Neo ESP-IDF port

- Repository: https://github.com/fsaev/ats-mini/tree/cmake_port
- The README describes ATS Neo as an ESP-IDF firmware fork of the official ATS Mini project.
- The branch has a component-oriented CMake layout, a dedicated SI473x component, and separated receiver modules under `main/`.

**Reuse decision:** Useful for ESP-IDF component organization, dependency boundaries, and migration examples. It is a receiver firmware port, not a boot manager. Our manager's existing CMake/component design should be compared selectively, not replaced wholesale.

### 7. Other projects surfaced by the ATS Mini project index

The official `awesome-ats-mini` index lists additional receiver forks and tools, including:
- `13HN2709/ats-mini`: V4 firmware fork with Wi-Fi control, frequency entry, VFO A/B, scanning, and memory features.
- `isod89/nova-firmware`: OSPI/QSPI receiver firmware with station lists and web tools.
- `sureshmagnolia/ESP32-SI4732-Radio`: receiver plus internet-radio features.
- `superogira/ats-mini`: browser control and signal charts.
- `Danucosukosuko/UnleashedATS`: receiver fork with a dedicated TEST-subtype recovery app; reviewed separately above.
- `kizomanizo/ats-mini-kizito`, `Ho52198/ats-mini-monster`, and others: UI, scan, and memory extensions.

The official organization also maintains `esp32-si4732-oshwhub` (original receiver hardware/source material), the archived `ATS_MINI` firmware, the `SI4735` library mirror, and `radio-schedules` (validated EiBi/Aoki/HFCC schedule conversion). These help with hardware provenance, receiver features, and radio data, but do not supply a boot-control journal or multi-project manager. The radio-schedules tool is unrelated to booting and should remain a separate data pipeline.

Most indexed repositories are receiver feature forks. Outside the DBFM and UnleashedATS recovery projects and the binary-only Diamond Dual Boot release, no additional source-level boot-control subsystem was identified in the reviewed index. The other forks may become useful for radio UI/features, but they are not current candidates for the boot-control journal or bootloader.

Index: https://github.com/esp32-si4732/awesome-ats-mini

## Compatibility matrix

| Source | Boot manager | OTA / image checks | ESP-IDF relevance | Direct reuse decision |
|---|---|---|---|---|
| Official ATS Mini | No | Yes; metadata, variant, bounded update | Arduino core on ESP32-S3 | Concepts only |
| GNBD DBFM | Yes; recovery-first | Yes; image structure + SHA-256 | Custom IDF 5.5.5 bootloader | Architecture reference only |
| Diamond Dual Boot | Yes; manager-first | Yes; slot-preserving OTA and post-write verification | Published binary images; source unavailable | Requirements reference only |
| DBFM Lite | Minimal recovery menu | No internal OTA/web update | Custom bootloader, 8 MB target | Do not transplant |
| UnleashedATS recovery | Manual TEST-app recovery + crash-loop handoff | OTA rollback and browser/GitHub recovery installer | Stock ESP-IDF TEST-app Kconfig | Recovery reference; partition/pin review required |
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

### Important implementation gap found in AMIR BOOT HUB trust validation

The current repository contains the *policy model* for package verification, but the reviewed code does not yet perform the cryptographic verification itself:

- `catalog.schema.json` requires an asset SHA-256 string, board variant, image size, OTA generation, and installer protocol range, but it has no catalogue signature or signer/key identifier fields.
- `ProjectPackage.signature_verified` is a boolean supplied by the caller. `plan_install()` checks that this boolean is true and that the SHA-256 field is syntactically 64 hexadecimal characters; it does not calculate the digest or verify a signature.
- `InstallTransaction.verify_package()` accepts boolean results for SHA-256, signature, board compatibility, and image-header checks. It is a host-testable transaction model, not a cryptographic implementation.
- `CatalogRepository` sorts and stores display summaries and asks a provider for details; it is not a network/catalogue trust verifier.

Therefore the existing specification's signed-catalogue and signed-package requirements are **future requirements**, not completed security features. Do not mark any project installable on the strength of the current boolean model. The current catalog correctly keeps the upstream ATS Mini entry as information-only pending verification.

**Required before enabling installation:** define a versioned signed-manifest format; choose a signature algorithm and implementation supported by the pinned ESP-IDF 5.5.6 toolchain; embed and protect a trusted public key; verify the signed catalogue before trusting asset URLs/metadata; calculate SHA-256 over the downloaded bytes; parse and validate the ESP image header/app descriptor and hardware variant; enforce size/protocol/generation/downgrade policy; and test altered manifests, substituted assets, truncated images, wrong variants, invalid signatures, and stale releases. Prefer existing ESP-IDF/mbedTLS primitives where their supported algorithms and boot/runtime footprint meet the requirement; do not add a second crypto stack without evidence of a gap.

## Recommended next work

1. Finish validation of the current BootControlService branch and keep PR #3 unmerged.
2. Implement actual cryptographic trust verification before changing any catalogue entry to installable. The current `signature_verified` and `sha256_matches` values are model inputs, not computed evidence.
3. Add host-only image-envelope validation tests for ESP image header, descriptor, image bounds, and a hardware/firmware compatibility marker before defining any production staging adapter. Reuse the official ESP-IDF image verification APIs where they cover the required checks.
4. Extend the existing transaction model with interruption points around: journal REQUESTED commit, clearing both OTA-data sectors, writing/validating OTA0 selection, RUNNING commit, and fallback to Factory. Keep the model aligned with pinned ESP-IDF 5.5.6 behavior, not DBFM's patched 5.5.5 selector.
5. Compare DBFM and UnleashedATS validation/recovery patterns with ESP-IDF's official APIs; avoid duplicate hashing or parser code unless a concrete gap is demonstrated.
6. Keep receiver OTA and BOOT HUB project staging separate. A receiver OTA image, a merged full-flash image, a manager image, and a project app image are different artifact types and must never be treated as interchangeable.
7. Do not choose a journal offset or copy any external partition table until physical flash capacity, backup/restore, NVS occupancy, and recovery have been proven on a sacrificial board.

## Source URLs

- https://github.com/esp32-si4732/ats-mini
- https://github.com/esp32-si4732/ats-nano
- https://github.com/esp32-si4732/awesome-ats-mini
- https://github.com/GNBD/ats-mini-dualboot
- https://github.com/khanfar/diamond-radio-ats-mini
- https://github.com/khanfar/diamond-radio-ats-mini-offline-tool
- https://github.com/fsaev/ats-mini/tree/cmake_port
- https://github.com/Danucosukosuko/UnleashedATS
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-guides/bootloader.html#boot-from-test-firmware
- https://github.com/13HN2709/ats-mini
- https://github.com/isod89/nova-firmware
- https://github.com/sureshmagnolia/ESP32-SI4732-Radio
