# AMIR BOOT HUB: Multi-Project Storage and Boot Architecture

**Status:** Alternative A research proposal only, not selected and not a flash-ready partition map  

> **Architecture status / unresolved fork:** The fixed pool of app partitions described in this document is Alternative A. `firmware/boot-hub/BOOT_CHAIN_DESIGN.md` also evaluates Alternative B: one bootable `ota_0` plus a separate data pool of stored project images. These models are mutually exclusive at the storage/boot-selection level. The current `project_allocator.py` is only a host-side prototype for Alternative A. Do not connect it to runtime or use it to generate a partition table until the architecture decision is made. See the architecture-fork section in `BOOT_CHAIN_DESIGN.md`.
**Target:** ATS Mini V4, ESP32-S3, OSPI and QSPI profiles kept separate

**Scope clarification:** All sections below describe Alternative A (multiple bootable app partitions). They are not an approved product architecture or implementation plan. ADR-0001 provisionally recommends studying Alternative B first, but remains unaccepted. Until the project owner chooses an architecture, no runtime, installer, registry, allocator, or partition-table work may assume either model.

## 1. Product model

AMIR BOOT HUB is a standalone project manager with a multi-project boot catalogue. It is not limited to two named systems or two permanently assigned slots.

The device presents one catalogue of installed projects. A project can be installed, launched, updated, backed up, restored, or removed independently. The manager owns project metadata, boot preference, storage accounting, and recovery.

The number of projects is constrained by actual flash capacity, partition geometry, and each project's image size. The UI must report capacity honestly and refuse an install that cannot fit safely.

## 2. Important distinction: logical dynamism vs physical partitioning

ESP-IDF uses a flash partition table. Application images must reside in valid app partitions with suitable offsets and sizes. The standard ESP-IDF bootloader recognizes app partitions and defined app subtypes; the documented OTA subtype range provides up to 16 OTA app slots. Partition entries are fixed by the flashed partition table, not allocated as arbitrary file extents at runtime.

For Alternative A, the proposed model is **dynamic project management over a pre-defined pool of app partitions**:

- The partition table defines a set of application slots with deliberate size classes.
- The manager discovers these slots at runtime and maintains an independent project registry.
- Empty slots are available for installation.
- An installer selects the smallest compatible empty slot that can contain the verified image.
- Uninstall clears the selected project slot and its registry entry only.
- Project settings and metadata are stored separately from executable images.
- A downloaded package cache is temporary and is never treated as a bootable project.

This provides more than two independently installed projects without pretending that flash partitions can be resized freely while running.

Alternative B (one bootable OTA0 plus a file-backed project-image pool) is documented separately in `firmware/boot-hub/BOOT_CHAIN_DESIGN.md` and `firmware/boot-hub/PROJECT_POOL_CAPACITY_STUDY.md`. It is not a minor extension of this allocator and must not be mixed with the app-slot model.

## 3. Slot sizing strategy

Do not copy the existing two-slot layout blindly. The current receiver firmware uses two 0x300000 app partitions, which is simple but wastes capacity when smaller projects are installed.

The proposed partition generator should support size classes rather than one universal slot size. Candidate classes are to be derived from a measured catalogue of real ATS Mini binaries, with alignment and growth headroom. The first release should prioritize fitting the current approximately 2 MB receiver firmware while allowing smaller projects to use smaller slots.

No final slot count or offset is approved yet. The design must account for:

- Manager image and its update/recovery strategy
- Second-stage bootloader and partition table
- NVS, boot-control metadata, and project registry
- Project app slots and at least one safe update/staging strategy
- Temporary download/cache space
- Existing settings and coredump needs
- Flash erase-sector and app alignment requirements

A project update must never erase the only known-good copy before the replacement is downloaded, verified, and accepted. If there is no spare compatible slot, the UI must clearly state that safe side-by-side update is unavailable and require an explicit maintenance path with a backup.

## 4. Boot policy

The manager must appear as the normal entry point on power-up. A project launch is an intentional handoff, not a permanent change that strands the user outside the manager.

The boot-control record should be redundant and power-loss tolerant. It should include a schema version, sequence counter, CRC, selected project ID, one-shot launch request, last known-good project, and failure counter.

Proposed reset flow:

1. ROM bootloader starts the AMIR second-stage bootloader.
2. The second-stage bootloader validates redundant boot-control metadata.
3. Unless a valid one-shot project-launch request exists, it launches the protected BOOT HUB manager image.
4. For a requested project launch, it validates the target app partition and consumes the one-shot request before handing off.
5. The project runs independently. A normal reset returns to the manager unless a new one-shot launch request has been committed.
6. If an image is invalid or repeatedly fails its health check, the manager marks it unhealthy and offers another installed project or recovery.

This policy requires a custom bootloader integration and must be proven on a test board before any user's device is modified. Do not assume the stock OTA boot-selection behavior alone implements this flow.

## 5. Project registry

The registry is separate from the online catalogue and separate from firmware image bytes. Each installed entry should contain:

- Stable project ID and human-readable name
- Publisher / maintainer and source URL
- Installed version and release channel
- Board profile (OSPI or QSPI; never interchangeable)
- App partition label, offset, and capacity
- Exact installed image length and SHA-256
- Installer protocol and image-format version
- Install timestamp and last successful launch
- Health state: ready, pending, unhealthy, invalid, or empty
- Optional user label, boot preference, and project-specific settings namespace

Registry writes use two copies or a journal with CRC and monotonic sequence numbers. A torn write must leave the previous valid registry recoverable.

## 6. Install, update, and remove transactions

### Install
1. Verify signed catalogue metadata and publisher policy.
2. Confirm exact board profile, image format, minimum manager protocol, and target slot capacity.
3. Download to staging storage; enforce declared maximum size.
4. Verify byte count, SHA-256, and signature before any app-slot erase.
5. Select a compatible empty slot using best-fit allocation.
6. Write only that slot, then read back and verify.
7. Commit the registry entry atomically.
8. Offer launch; do not silently change the default project.

### Update
1. Keep the current installed image intact.
2. Prefer a second compatible slot for the new version.
3. Verify and write the new image, then perform a trial launch.
4. Mark it known-good only after the health check.
5. Keep the previous version until the user or retention policy removes it.

If no second compatible slot exists, explain the limitation and require a verified backup plus explicit confirmation before an in-place replacement.

### Uninstall
1. Reject removal of the manager, bootloader, partition table, or active execution target.
2. If the project is the default, require choosing a replacement default.
3. Clear its registry entry transactionally.
4. Erase only its exact app partition, never neighboring partitions.
5. Re-scan and verify the slot is empty.

## 7. Online catalogue and trust

The catalogue is a discovery source, not permission to execute arbitrary binaries. Every installable release needs a signed catalogue entry, HTTPS asset URL, exact size, SHA-256, board variant, app image format, target slot requirements, protocol compatibility, and source/release metadata.

AMIR EDITION remains featured and pinned at the top, but users remain free to install other compatible projects.

A project may be listed as information-only or USB-only if its image format, hardware target, licence, signature, or compatibility is not verified. A public GitHub repository does not automatically make a project installable.

The catalogue signing private key stays offline and outside the repository and device. The device contains only trusted public verification material. SHA-256 detects corruption; the signature authenticates the catalogue publisher.

## 8. Capacity reporting

The manager must distinguish:
- Physical flash capacity detected from the chip
- Capacity described by the active partition table
- Total app-slot capacity
- Occupied app-slot capacity
- Empty compatible slots
- Staging/cache capacity
- Reserved manager, metadata, settings, and recovery regions

Never label unpartitioned flash as available project space. It is not usable until a validated partition migration explicitly assigns it.

## 9. Hardware facts and current blocker

The current repository build profiles explicitly set `FlashSize=8M` for both OSPI and QSPI. The current `ats-mini/partitions.csv` ends at 0x800000 and defines:

- NVS: 0x9000 + 0x5000
- OTA metadata: 0xE000 + 0x2000
- App 0: 0x10000 + 0x300000
- App 1: 0x310000 + 0x300000
- LittleFS: 0x610000 + 0x1D0000
- Settings: 0x7E0000 + 0x10000
- Coredump: 0x7F0000 + 0x10000

The user's module has been reported as 16 MB flash, but the current firmware build configuration and partition map describe 8 MB. The extra physical address range must not be assumed usable. Before drafting a final 16 MB map, read the flash JEDEC ID/capacity from the actual board, confirm the exact module variant, inspect the complete current flash image, and verify how the Arduino-ESP32 build tooling handles the 8 MB profile.

OSPI and QSPI remain separate hardware profiles. A project built for one must not be offered to the other without explicit compatibility evidence.

## 10. Initial read-only partition audit

A read-only audit utility now exists at `tools/boot-hub/partition_audit.py`, with host-side unit tests in `tools/boot-hub/tests/` and a dedicated CI workflow in `.github/workflows/boot-hub-ci.yml`.

The current CSV was independently checked against both candidate capacities:

- 8 MiB: all seven declared partitions fit; the final declared partition ends exactly at 0x800000.
- 16 MiB: the same table still ends at 0x800000, leaving 0x800000 bytes above it unassigned. This upper half is **not** counted as available project storage.

The seven declared partitions account for 0x7F7000 bytes. The reserved ROM/bootloader and partition-table area occupies the initial address range. The existing firmware build profiles still explicitly select `FlashSize=8M`; this audit does not change that setting.

The audit utility checks duplicate labels, overlap, app/data alignment, and flash-boundary violations. It is read-only and does not generate or flash a new table. The CI workflow has been added, but its execution result must be checked separately before calling the tests CI-passing.

## 11. Security and recovery constraints

- Do not enable irreversible eFuses or Flash Encryption as part of early development.
- Evaluate Secure Boot and Flash Encryption only after the signing, update, key custody, and recovery design is mature.
- Preserve the ESP32-S3 ROM USB download recovery route.
- Require a verified full-flash backup before bootloader or partition-table migration.
- Never perform a full-chip erase by default.
- Keep manager and boot-control metadata outside ordinary project install/remove operations.
- Test interrupted downloads, power loss during writes, corrupted registry records, invalid images, and failed first boot on a spare device.

## 12. Decision gates

The following are approved architectural directions:
- Standalone BOOT HUB manager
- More than two installed projects
- Independent project install/update/remove
- Catalogue-driven discovery with signature and hash verification
- Best-fit allocation across a fixed pool of app partitions in the first safe implementation
- A future research path for genuinely variable-sized image storage

The following are not yet approved:
- Exact partition offsets and sizes
- Exact number of project slots
- A truly arbitrary variable-sized executable pool
- Bootloader update mechanism
- Production signing key and Secure Boot fuse policy
- Any flash write to the user's ATS Mini

## References

- Espressif ESP32-S3 Partition Tables: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/partition-tables.html
- Espressif ESP32-S3 Secure Boot v2: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/secure-boot-v2.html
- Espressif ESP32-S3 Flash Encryption: https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/security/flash-encryption.html
