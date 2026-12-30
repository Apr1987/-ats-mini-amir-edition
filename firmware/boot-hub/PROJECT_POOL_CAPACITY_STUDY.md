# BOOT HUB project-pool capacity study

**Status:** Engineering estimate only; not an approved partition table.  
**Date:** 2026-12-28  
**Scope:** Alternative B: stable Factory manager + one OTA0 execution slot + stored-image pool.  
**Safety:** This is a capacity study, not deployment approval. Separate BOOT HUB prototype runtime and bootloader code now exists in this branch, but the study has not changed the active receiver partition table, production sdkconfig, or physical device state.

## 1. Executive result

The current 8 MiB receiver layout can be rearranged on paper to provide approximately **1.992 MiB gross** for a dedicated project-image pool while retaining the current receiver NVS, LittleFS, settings, and coredump partition capacities. This is not enough to guarantee even one maximum-size 3 MiB app image, and it is tight for a receiver image described elsewhere in this repository as approximately 2 MiB.

A 16 MiB layout can, on paper, provide a **9.9296875 MiB gross** project pool while retaining the same sizes for the existing receiver data partitions, one 3 MiB OTA0, a 1 MiB Factory manager, and a dedicated 8 KiB boot-control partition. This would fit three 3 MiB images only in the raw arithmetic, leaving about 0.93 MiB before pool metadata, alignment, filesystem/extent overhead, and recovery reserve. The actual installable count must therefore be lower or image sizes smaller.

**Hardware evidence update (2026-12-29):** a read-only owner-run ESP32-S3 `flash-id` probe directly confirmed 16 MiB physical Flash (manufacturer 0x46, device 0x4018) and 8 MiB AP_3v3 PSRAM. The eFuse summary reports Quad Flash. The receiver and primary BOOT HUB profiles intentionally remain configured for the existing 8 MiB partition map. The 16 MiB capacity is real, but its upper half is not part of the active map and is not approved for use.

## 2. Fixed assumptions used for both sketches

These are planning assumptions, not hardware measurements:

- Factory manager partition: 1 MiB in the 8 MiB sketch and 3 MiB in the 16 MiB candidate. The current measured BOOT HUB manager images are 1,184,464 bytes (OSPI) and 1,183,184 bytes (QSPI); rollback-candidate builds are 1,191,120 and 1,189,840 bytes. Therefore the 1 MiB Factory in the 8 MiB sketch is too small and CI now asserts its rejection. The 3 MiB Factory in the 16 MiB candidate fits the current manager image, but this is still a candidate layout, not deployment approval.
- Single OTA0 execution partition: 3 MiB, matching the current receiver app-slot capacity. This is a conservative capacity target, not a claim that every project requires 3 MiB.
- Boot-control journal: dedicated 8 KiB partition, two independently erasable 4 KiB sectors. The current two-record journal's logical record size is 224 bytes, but each slot must own a full erase sector.
- Preserve the existing receiver data partition capacities: NVS 0x5000, OTA metadata 0x2000, LittleFS 0x1D0000, settings NVS 0x10000, and coredump 0x10000.
- Preserve 4 KiB data alignment and 64 KiB app-offset alignment.
- The project pool is a dedicated data partition with a custom data subtype. Its internal allocator/extent format is not designed here.
- Pool figures are gross partition capacity. They do not subtract image metadata, registry, alignment loss, temporary download space, integrity records, or recovery reserve.

## 3. Conditional 8 MiB layout sketch

| Partition | Offset | Size | Notes |
|---|---:|---:|---|
| nvs | 0x9000 | 0x5000 | Preserve current |
| otadata | 0xE000 | 0x2000 | Preserve ESP-IDF OTA metadata |
| ota0 | 0x10000 | 0x300000 | Sole bootable project slot |
| factory | 0x310000 | 0x100000 | Stable BOOT HUB manager |
| bootctl | 0x410000 | 0x2000 | Two 4 KiB journal sectors |
| project_pool | 0x412000 | 0x1FE000 | **1.992 MiB** gross pool |
| littlefs | 0x610000 | 0x1D0000 | Preserve current capacity |
| settings | 0x7E0000 | 0x10000 | Preserve current NVS capacity |
| coredump | 0x7F0000 | 0x10000 | Preserve current capacity |

The project-pool size is 0x1FE000 = **2,088,960 bytes (1.9921875 MiB)**. The table ends at 0x800000 exactly.

Consequences:
- It cannot hold a 3 MiB maximum-capacity image.
- It is smaller than a 2 MiB image before any metadata or safety reserve.
- It may hold multiple smaller images, but no useful project count can be promised until a real release-image size distribution and pool format are measured.
- The original app1 region is being divided among Factory, bootctl, and project_pool. This is a major partition migration, not an in-place addition.

## 4. Conditional 16 MiB layout sketch

This sketch retains the same Factory, OTA0, bootctl and receiver data capacities, and places the larger pool before relocated LittleFS/settings/coredump partitions.

| Partition | Offset | Size | Notes |
|---|---:|---:|---|
| nvs | 0x9000 | 0x5000 | Preserve current |
| otadata | 0xE000 | 0x2000 | Preserve ESP-IDF OTA metadata |
| ota0 | 0x10000 | 0x300000 | Sole bootable project slot |
| factory | 0x310000 | 0x100000 | Stable BOOT HUB manager |
| bootctl | 0x410000 | 0x2000 | Two 4 KiB journal sectors |
| project_pool | 0x412000 | 0x9EE000 | **9.9296875 MiB gross** |
| littlefs | 0xE10000 | 0x1D0000 | Relocated, same capacity |
| settings | 0xFE0000 | 0x10000 | Relocated, same capacity |
| coredump | 0xFF0000 | 0x10000 | Relocated, same capacity |

The table ends exactly at 0x1000000 (16 MiB). The project pool is 0x9EE000 = **10,412,032 bytes (9.9296875 MiB)**.

Raw arithmetic only:
- Three 3 MiB images consume 9 MiB, leaving 0xEE000 (0.9296875 MiB) gross for all pool metadata, alignment, reserve, and recovery.
- Five 1.8 MiB images consume 9 MiB, leaving 0.9296875 MiB gross.
- Neither count is an approved install capacity. The actual pool must reserve space for atomic metadata updates, interrupted downloads, and recovery. A design that consumes every last byte is not acceptable.

This 16 MiB sketch moves LittleFS, settings and coredump to new offsets. Their labels and sizes remain the same, but existing data will not magically move. A verified export/copy/restore migration is required. The table is not approved.

## 5. What these sketches do and do not prove

They demonstrate that a coherent Factory + one OTA0 + bootctl + project-pool geometry can be drawn without overlapping the preserved receiver data capacities, under either an 8 MiB or 16 MiB total-flash assumption.

They do **not** prove:
- that the active on-device partition table matches the repository CSV;
- that the Factory manager fits after future signature verification and feature work;
- that the current receiver app fits in a 3 MiB OTA0 after all build options;
- that the ESP-IDF bootloader accepts the proposed partition ordering without additional configuration;
- that a raw project pool is preferable to a filesystem or a different storage architecture;
- that the project pool can be safely written, resumed, compacted, or recovered;
- that current NVS/LittleFS data can be migrated without loss.

## 6. Required capacity measurements before accepting a layout

1. **Completed:** read Flash JEDEC ID and capacity using a read-only identification path on the exact board. The result is 16 MiB Flash; retain the evidence in `READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md`.
2. Read and save the active partition table from the device.
3. Capture a full-chip image, hash it, and verify restore on a sacrificial board.
4. Build the receiver and manager with the intended production configuration and record exact BIN sizes for both OSPI and QSPI.
5. Establish the product requirement for maximum installed projects, maximum package size, retention of old versions, and minimum free-space/recovery reserve.
6. Measure current LittleFS occupancy and export/measure NVS contents before any relocation.
7. Prototype the 8 KiB bootctl partition and verify bootloader/application flash API compatibility, including erase and write alignment.
8. Build and audit each candidate table with the pinned ESP-IDF 5.5.6 partition generator and bootloader.
9. Failure-inject every data-pool metadata commit, download interruption, source verification, OTA0 staging and readback boundary on a sacrificial board.
10. Re-run size, IRAM, internal RAM, stack, boot-time, and write-amplification measurements.

## 7. Recommendation

Do not approve the 8 MiB layout as the multi-project target: its gross pool is too small to guarantee even one maximum-size image and has little practical headroom.

The 16 MiB sketch is now the only capacity scenario worth further study for this unit because read-only identification confirmed 16 MiB physical Flash. It is still **not approved**: a full backup/restore path, exact PCB/PSRAM bus identification, data migration, signed-image trust, and sacrificial-board recovery tests remain mandatory. The active receiver partition map stays 8 MiB until those gates are reviewed and explicitly approved.

No partition offsets are approved by this study. BOOT HUB prototype firmware and bootloader sources are maintained separately, but no production partition table or production Kconfig has been selected, and no physical device has been changed.


## 8. Stock bootloader fallback ordering cross-check

The proposed 8 MiB and 16 MiB sketches place OTA0 at a lower flash offset than the Factory manager. A pinned ESP-IDF v5.5.6 source review confirms that this physical order does not, by itself, prevent Factory fallback:

- `bootloader_utility_load_partition_table()` stores the Factory partition separately in `bootloader_state_t::factory` and stores OTA slots by OTA subtype/index.
- `FACTORY_INDEX` is the special index `-1`; `index_to_partition()` maps that index to the separately stored Factory position.
- `bootloader_utility_load_boot_image()` tries the selected OTA slot and then walks backwards through `FACTORY_INDEX`, so with only OTA0 present an invalid OTA0 can fall back to Factory.

Pinned source: [bootloader_utility.c](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/src/bootloader_utility.c), [bootloader_utility.h](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/private_include/bootloader_utility.h), and [bootloader_config.h](https://github.com/espressif/esp-idf/blob/v5.5.6/components/bootloader_support/private_include/bootloader_config.h).

This resolves only the source-level index/fallback question. It does not validate the proposed partition CSV, the custom boot-control hook, the bootloader build, or any device behavior. The final table still needs generation, binary inspection, CI and sacrificial-board failure testing.


## 9. Candidate CSVs and pinned-generator validation

The two geometries are now represented as explicitly non-production candidate files:

- `partition-candidates/ats-mini-boot-hub-8mb.csv`
- `partition-candidates/ats-mini-boot-hub-16mb.csv`

Both files are labelled experimental and are not referenced by any firmware build configuration. They use ESP-IDF custom data subtype `0x41` for the dedicated boot-control region and `0x40` for the project pool. The custom subtypes are numeric because ESP-IDF permits application-defined data subtypes in the custom range; the exact values are now reserved by these candidate sketches only, not a production ABI decision.

The BOOT HUB CI was extended to:

1. Run the existing host partition auditor on each candidate at its intended 8 MiB or 16 MiB capacity.
2. Run the pinned ESP-IDF v5.5.6 `gen_esp32part.py` against each candidate with the corresponding `--flash-size` limit.
3. Decode each generated binary back to CSV and assert that the two custom subtype values survived the round trip.
4. Check that the generated partition-table payload is the expected 3072 bytes before the partition-table sector padding/signature area.

This is the first validation by the actual pinned ESP-IDF partition generator, rather than only the repository's geometry auditor. It remains pending until CI completes on the commit containing these changes. It still does not validate the bootloader build against either candidate, the manager/receiver image fit, migration, or physical hardware.

The CSV files are not selected by `sdkconfig`, the receiver build, or the BOOT HUB runtime. No production partition table or device state changed.


## 10. Correction against the checked-in 16 MiB candidate (2026-12-29)

The 16 MiB candidate CSV currently in this branch differs from the earlier 3 MiB OTA0 assumption in Sections 1, 2 and 4 above. The CSV is the authoritative geometry for this comparison:

| Partition | Candidate size |
|---|---:|
| Factory | 3 MiB |
| OTA0 | 0x140000 = 1.25 MiB |
| bootctl | 8 KiB |
| project_pool | 0x9AE000 = 9.6796875 MiB gross |

The pool's first 64 KiB is reserved for the two registry banks, so the gross extent area before per-image erase alignment and safety reserve is smaller still. The 6 MiB catalog/package ceiling cannot be staged into this 1.25 MiB OTA0. Any claim that the current candidate supports universal staging is incorrect. Staged launch can only be considered for images proven to fit OTA0; the exact usable maximum must be derived from the generated table and ESP image constraints.

Read-only JEDEC identification has now directly confirmed 16 MiB physical Flash and 8 MiB PSRAM. This supersedes the earlier wording that capacity was merely unreported. It does not replace active partition-table capture, exact PCB/PSRAM bus identification, or full backup/restore proof. The eFuse reports Quad Flash; both OSPI and QSPI software profiles must still be reconciled with the actual PSRAM wiring before any write test.

A custom Direct project-pool selector already exists in the bootloader component and is gated off by default. It performs source-extent image verification and requests the ESP-IDF boot-image loader with the selected image position. This is a prototype path only; no successful device boot, RSA trust-chain proof, failure recovery, or power-cut test has been established. The application also keeps launch unavailable with a hard-coded false readiness gate.

**Superseding interpretation:** use the 16 MiB candidate only as a geometry study. Preserve the hybrid architecture, use Staged only for images that fit a verified execution slot, and prioritize proving the existing Direct loader for larger images. Do not enable either path, change the candidate table, or migrate the receiver until CI, signed-image trust, board geometry, read-only backup and sacrificial-board failure tests all pass. This correction does not approve any partition layout or authorize flash writes.
