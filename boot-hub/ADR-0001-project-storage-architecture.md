# ADR-0001: AMIR BOOT HUB project storage architecture

- Status: **Proposed, not accepted**
- Date: 2026-12-28
- Scope: AMIR BOOT HUB project installation, storage, launch and recovery
- Decision authority: project owner
- Safety: documentation only; no partition table, Kconfig, boot path or device state changed

## Context

The repository contains two competing models:

1. `boot-hub/MULTI_PROJECT_STORAGE.md` and `tools/boot-hub/project_allocator.py` describe multiple bootable ESP-IDF app partitions, with one installed project per app slot.
2. `firmware/boot-hub/BOOT_CHAIN_DESIGN.md` describes a stable Factory manager, one bootable `ota_0`, and a separate data pool holding stored project images. The selected image is staged into `ota_0` before launch.

These are different storage and boot architectures. The app-slot allocator cannot be reused as a data-pool allocator. Neither proposal is currently connected to production runtime.

## Verified capacity facts

### Receiver partition table in this repository

The current `ats-mini/partitions.csv` declares:

| Partition | Offset | Size | Purpose |
|---|---:|---:|---|
| nvs | 0x9000 | 0x5000 | NVS |
| otadata | 0xE000 | 0x2000 | OTA selection metadata |
| app0 | 0x10000 | 0x300000 | OTA app 0 |
| app1 | 0x310000 | 0x300000 | OTA app 1 |
| littlefs | 0x610000 | 0x1D0000 | LittleFS |
| settings | 0x7E0000 | 0x10000 | Settings |
| coredump | 0x7F0000 | 0x10000 | Core dump |

The table ends at 0x800000 (8 MiB). Each app partition is 3 MiB. LittleFS is 0x1D0000 bytes (1.8125 MiB). Therefore, the current LittleFS partition cannot hold a full-size image that occupies the entire 3 MiB app capacity. It may hold smaller images, but that is not a guaranteed multi-project capacity.

### Current BOOT HUB CI artifact

The reviewed ESP-IDF 5.5.6 OSPI/QSPI CI artifact used an 8 MiB flash configuration with a 1 MiB Factory application and no `otadata`, `ota_0` or `ota_1` partition. This is the current CI build layout, not a physical readout of the user's radio and not a flash migration plan.

**Consequence:** neither the receiver partition table nor the current BOOT HUB CI partition table is already a ready-made implementation of the proposed Factory + one OTA0 + multi-project data-pool design.

## CI build measurements (ESP-IDF 5.5.6)

The completed CI run for code head `cfc1ddecb7f4f27116d4dfa18e7b7987519f45fe` successfully built both board profiles and uploaded the ELF, BIN, MAP, sdkconfig and GCC stack-usage reports. These are build-runner measurements, not measurements from a physical ATS Mini.

| Metric | OSPI | QSPI |
|---|---:|---:|
| Application binary | 862,240 bytes (0xD2820) | 860,944 bytes (0xD2310) |
| Smallest app partition in current default CI table | 1,048,576 bytes | 1,048,576 bytes |
| Remaining app partition space | 186,336 bytes (about 18%) | 187,632 bytes (about 18%) |
| Bootloader binary | 23,136 bytes | 23,136 bytes |

The OSPI/QSPI application binary difference is 1,296 bytes. Both builds passed the workflow's explicit 8 MiB flash, QIO/80 MHz, 80 MHz CPU, PSRAM mode/speed, capability-allocation and internal-task-stack configuration checks. The current build still uses ESP-IDF's default Factory-only partition layout; this does not demonstrate a Factory + OTA0 + data-pool layout.

GCC `.su` reports show the largest individual static stack frames in the fixed journal store are 1,136 bytes in `FixedBootControlStore::initialize()` and `commit()`, identical in both profiles. Other large individual frames include `UiDisplayRenderer::render()` at 848 bytes and `UiRuntime::step()` at 704 bytes. These are per-function compiler estimates, not measured maximum call-chain stack consumption or proof of runtime headroom. The fixed-store frames deserve review before adding a boot-time caller with a small task stack.

The current Factory application uses roughly 82% of its 1 MiB app partition before any future signed-image configuration or metadata overhead. A larger manager image or additional signature/verification code must be measured again; the current free space is not a guaranteed reserve.

## Alternatives

### A. Multiple bootable app slots

**Model:** each project occupies a separate ESP-IDF app partition.

Advantages:
- Projects are already in bootable image partitions; no copy-to-OTA0 staging step on every launch.
- App partition boundaries provide natural maximum image sizes.
- A project update can target a spare app partition while retaining the current image.

Risks and costs:
- The stock ESP-IDF bootloader may try other app partitions after the selected image fails validation. That can violate the requirement to launch exactly the requested project.
- The current shared boot record permits OTA slot 0 only; arbitrary project slot selection is not implemented.
- A stable Factory manager plus multiple project app slots consumes more app-partition capacity than the current receiver layout provides without a deliberate repartition.
- Every app slot must be inventoried and tied to a trusted board/flash geometry. The host allocator cannot establish physical geometry.

Required before adoption:
- Define a deterministic selector that never silently boots a different project.
- Decide how Factory and recovery coexist with project slots.
- Add power-cut and invalid-image tests for every selector transition.
- Measure bootloader and app sizes for OSPI and QSPI.

### B. One bootable project slot plus a stored-image pool

**Model:** Factory is the stable manager, exactly one `ota_0` is the project execution slot, and a separate data pool stores installed project images. Launch stages the selected image into `ota_0`.

Advantages:
- The stock fallback path from a failed sole OTA0 image can return to Factory without selecting another installed project.
- Project storage can be managed independently from bootable app slots.
- The existing one-shot REQUESTED/RUNNING/RETURN_MANAGER boot protocol aligns with this model.

Risks and costs:
- Every launch writes the selected image into OTA0, adding latency and flash wear.
- The data pool must hold all installed images and metadata. The existing 1.8125 MiB LittleFS partition cannot guarantee storage of even one maximum-size 3 MiB image.
- A dedicated raw data partition or filesystem redesign is required. The exact extent/file format, erase geometry, wear management and power-loss recovery are not implemented.
- Staging and launch are separate transactions. A torn staging write must never produce a launch request.
- A signed app image must be verified by the official ESP-IDF mechanism before it becomes eligible for launch. ESP-IDF 5.5.6 exposes esp_image_verify() over an esp_partition_pos_t { offset, size }, so verification is not limited by the API to an OTA app partition; the data-pool staging path still needs its own bounded write/readback implementation. esp_ota_begin() itself remains restricted to OTA app partitions.

Required before adoption:
- Define a storage pool with proven capacity for the desired number and maximum size of projects.
- Implement resumable/atomic staging and failure recovery.
- Validate the stored data-pool extent with ESP-IDF image APIs, copy it to OTA0, then independently verify OTA0's final bytes (signature, exact image length and authenticated digest) before committing REQUESTED. Prototype direct esp_image_verify(ESP_IMAGE_VERIFY, &position, &metadata) against a signed app image stored in a data-partition extent, and confirm the exact v5.5.6 no-hardware-Secure-Boot trust-key behavior. Inject corruption between source verification and OTA0 copy/read-back.
- Measure launch latency, flash write amplification, erase endurance impact, and memory use.

### C. External project storage

**Model:** store project packages outside internal flash, such as on a removable or external storage device, then stage the selected project into OTA0.

Advantages:
- More project capacity without shrinking the internal app or settings partitions.
- Internal flash holds only the manager, one execution slot and small metadata.

Risks and costs:
- Adds external storage hardware, driver, mount/recovery complexity and connector/board constraints.
- Not a drop-in option for existing ATS Mini hardware unless the required interface and physical device are actually available.
- External storage must not be trusted without authenticated manifests and image signatures.

This option is not considered viable for the current hardware until the board's available external storage interfaces are confirmed.

## Provisional recommendation

**Prefer Alternative B for the first hardware milestone, but do not approve or implement its partition layout yet.**

Reason: the project's current boot-chain objective is to keep a stable Factory manager and avoid the stock bootloader's multi-OTA fallback selecting an unintended project. A sole OTA0 execution slot fits that safety objective better than multiple directly bootable project slots.

However, Alternative B is viable only if the capacity study proves the data pool can hold the intended number and size of projects. The current 1.8125 MiB LittleFS partition does not prove that. The actual flash geometry and board revision must be confirmed before a partition proposal is made.

If the capacity target cannot be met internally, revisit Alternative A with a deterministic selector or Alternative C with verified external storage. Do not silently downgrade the maximum project size or number of projects.

## Required measurements and acceptance criteria

Before converting this proposal to Accepted:

1. Confirm actual flash size and part identity on the target OSPI and QSPI board variants using read-only identification. Do not erase or write.
2. Record current partition table and exact application image sizes from known-good builds.
3. Define product requirements: maximum installed project count, maximum package size, whether old versions are retained, and minimum free-space reserve.
4. Calculate worst-case data-pool capacity including metadata, alignment, filesystem overhead, temporary/staging space and recovery reserve.
5. Measure staging time and bytes written for a maximum-size image.
6. Demonstrate power-cut and corruption recovery during download, data-pool commit, source-extent verification, OTA0 staging, final OTA0 verification and launch-record commit.
7. Confirm signed-app verification behavior with ESP-IDF 5.5.6 for both OSPI and QSPI profiles, including direct verification from a non-app data extent and the running-manager trust-key anchor.
8. Compare bootloader/app binary sizes, RAM/PSRAM peaks, boot time and energy for the selected layout.
9. Keep an independently bootable recovery route and prove it before any migration.

## Explicit non-goals

- No partition offsets or sizes are approved by this ADR.
- No production allocator is selected.
- No changes to `ats-mini/partitions.csv`, BOOT HUB sdkconfig, bootloader hook or app runtime are authorized by this document.
- No Flash erase/write, OTA, boot selection change or physical-device test is authorized.
- No PR merge is authorized.

## Decision record

Pending project-owner review. The provisional recommendation is Alternative B, subject to the capacity and recovery gates above.


## Capacity-study follow-up (2026-12-28)

See [PROJECT_POOL_CAPACITY_STUDY.md](../firmware/boot-hub/PROJECT_POOL_CAPACITY_STUDY.md) for conditional, non-approved 8 MiB and 16 MiB layout sketches. Preserving the current receiver data partition capacities while assigning a 1 MiB Factory manager, one 3 MiB OTA0, and a dedicated 8 KiB bootctl partition yields only 0x1FE000 (1.992 MiB gross) for the project pool on an 8 MiB device. A 16 MiB sketch can provide 0x9EE000 (9.9296875 MiB gross) by relocating LittleFS/settings/coredump to the upper flash region, but requires verified flash identification and a data migration. Both figures are gross and exclude pool metadata and recovery reserve. The repository build profiles still explicitly select 8 MiB; no physical 16 MiB capacity is confirmed. This follow-up does not accept Alternative B or approve either partition map.


## Candidate CSV validation pipeline

The conditional layouts are now captured as non-production CSVs under `firmware/boot-hub/partition-candidates/`. The BOOT HUB CI runs the repository auditor on both and invokes the pinned ESP-IDF v5.5.6 partition generator with explicit 8 MiB / 16 MiB flash limits, then decodes the generated binary back to CSV. See [PROJECT_POOL_CAPACITY_STUDY.md](../firmware/boot-hub/PROJECT_POOL_CAPACITY_STUDY.md) for the exact candidates and scope. This pipeline does not approve either layout or change the active receiver partition table.


## Superseding architecture proposal (2026-12-29)

The provisional preference for Alternative B in this ADR is superseded as a product-architecture recommendation by [ADR-0002: Hybrid dynamic project storage and execution](../firmware/boot-hub/ADR-0002-hybrid-project-execution.md). ADR-0002 proposes a storage-independent project model with Direct and Staged execution backends, while retaining Staged as the first practical implementation milestone. The A/B analysis and measurements in this ADR remain valid research inputs; neither physical layout is approved. ADR-0002 is itself Proposed for prototype and does not authorize runtime integration, partition changes, flash writes or device migration.
