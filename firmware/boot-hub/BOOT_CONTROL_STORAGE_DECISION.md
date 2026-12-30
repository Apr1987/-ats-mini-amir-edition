# BOOT HUB Boot-Control Storage Decision

**Decision status:** No physical storage location approved.  
**Scope:** Two-copy Schema 2 boot-control journal for ATS Mini V4 / ESP32-S3.  
**Decision type:** Safety constraint and candidate evaluation, not a partition migration plan.

## 1. Decision summary

Do not connect `FixedBootControlStore` to physical flash yet.

The store requires two independently erasable and independently verifiable regions. The current partition map has no dedicated boot-control partition, and the receiver actively uses the existing `settings` partition as NVS. There is no evidence that any current region can be repurposed without risking user settings, receiver state, LittleFS data, coredump data, or boot recovery.

The implementation must remain read-only at the hardware boundary until a physical layout, backup procedure, migration procedure, and recovery test are approved.

## 2. Verified repository facts

The current `ats-mini/partitions.csv` declares this 8 MiB layout:

| Label | Type / subtype | Offset | Size | End |
|---|---|---:|---:|---:|
| `nvs` | data / nvs | `0x9000` | `0x5000` | `0xE000` |
| `otadata` | data / ota | `0xE000` | `0x2000` | `0x10000` |
| `app0` | app / ota_0 | `0x10000` | `0x300000` | `0x310000` |
| `app1` | app / ota_1 | `0x310000` | `0x300000` | `0x610000` |
| `littlefs` | data / littlefs | `0x610000` | `0x1D0000` | `0x7E0000` |
| `settings` | data / nvs | `0x7E0000` | `0x10000` | `0x7F0000` |
| `coredump` | data / coredump | `0x7F0000` | `0x10000` | `0x800000` |

Both ESP-IDF profiles currently configure 8 MiB flash. The declared partition map ends at `0x800000`; do not assume any larger physical capacity is available until the actual chip and complete flash image are read from the board.

The receiver source defines `STORAGE_PARTITION` as `"settings"`. Its Preferences/NVS code uses that partition for at least the `settings`, `bands`, `memories`, and `storage` namespaces. The receiver also has a dedicated `littlefs` partition. A source-level follow-up confirmed that `diskInit()` in `ats-mini/Storage.cpp` mounts LittleFS at `/littlefs` using the `littlefs` partition label. When forced, or when its stored filesystem-version marker does not match, it calls `LittleFS.format()` before mounting. This is direct evidence that LittleFS is an actively managed receiver filesystem, not spare raw flash.

Consequently:

- `settings` is not unused space.
- Its NVS pages cannot be treated as raw sectors by a second writer.
- Shrinking or splitting it may destroy existing NVS entries unless a migration is designed and verified.
- `littlefs` is actively mounted by the receiver and can be formatted by its storage initialization path; it must not be shared with a raw journal or silently repurposed as a project pool.
- `otadata` belongs to ESP-IDF OTA selection and must not be repurposed.
- `coredump` is reserved for crash data and must not be overwritten.

## 3. Physical requirements for any future layout

The selected journal location must satisfy all of the following:

1. Two full erase sectors, each at least the actual flash erase granularity (currently plan against 4 KiB, then verify the exact chip/API).
2. Sector A and sector B must not share an erase sector with each other, the partition table, bootloader, OTA metadata, app images, NVS, LittleFS, or coredump.
3. The partition table must declare the storage explicitly, with a stable label and alignment accepted by the selected ESP-IDF version.
4. Only the boot-control adapter may write the region. Manager and bootloader readers must agree on the exact byte layout and offsets.
5. Writes must obey the selected flash API's alignment and encryption requirements. If flash encryption is enabled later, re-evaluate write granularity and source-buffer mutation requirements before use.
6. Erase/write/readback failures must leave the other valid record intact.
7. Bootstrap must require both entire sectors to be erased. Any non-erased invalid data means recovery, not automatic erase.
8. The bootloader implementation must use APIs available in the second-stage bootloader build, not application-only NVS or filesystem APIs.
9. The partition audit must prove non-overlap, alignment, and flash-boundary compliance for both board profiles.
10. A full-chip backup and verified restore must be demonstrated on a sacrificial board before touching the user's device.

The 224-byte record is much smaller than one erase sector. The physical adapter must nevertheless own and erase a complete sector per logical slot; erasing only 224 bytes is not a valid flash operation.

## 4. Candidate evaluation

### Candidate A: carve 8 KiB from the existing `settings` partition

A possible future experiment is to reserve two 4 KiB sectors at the end of the current `settings` range and reduce the NVS partition by 8 KiB while preserving its start offset.

**Not approved.** The current receiver stores settings, bands, memories, and storage metadata in this NVS partition. Repository inspection does not establish where its live NVS pages reside, how much free capacity remains, or whether the tail sectors can be removed without losing live entries. The NVS partition may use any page in its declared range.

This candidate requires:
- exporting all required NVS namespaces and keys;
- measuring real NVS occupancy on a backup image;
- proving a supported NVS migration/reinitialization sequence;
- validating that the receiver can read all migrated preferences;
- restoring the original image if any step fails.

No offset or size change is authorized by this document.

### Candidate B: allocate a dedicated partition from another existing region

No existing region is approved for this. Taking sectors from `littlefs`, either app partition, `otadata`, or `coredump` has direct data-loss or boot-integrity risk. A future partition-table redesign may create a dedicated `bootctl` data partition, but it must be considered together with manager image placement, multi-project app slots, staging, registry, recovery, and the actual flash capacity.

### Candidate C: use NVS key/value storage

NVS is appropriate for application settings, but it is not automatically equivalent to the raw two-sector contract expected by the current fixed journal store. The second-stage bootloader must also be able to read and update the chosen format using bootloader-available APIs. This alternative would require a separately designed bootloader-compatible NVS/metadata protocol and power-loss analysis. Do not point `FixedBootControlStore` at an NVS partition.

## 5. Required investigation before choosing an offset

1. Confirm exact ATS Mini V4 PCB/module revision.
2. Read the flash JEDEC ID and capacity on the physical board; do not infer capacity from PSRAM or product labels.
3. Capture a full-chip image and verify its hash and restore procedure on a sacrificial board.
4. Inspect the active partition table from the device, not only the repository CSV.
5. Export the receiver's `settings` NVS namespaces and quantify live/free pages using the correct ESP-IDF/Arduino-ESP32 tooling.
6. Confirm actual flash erase size and the ESP-IDF 5.5.6 bootloader flash APIs, including write alignment and any encryption constraints.
7. Draft a candidate partition table and run the partition audit against every supported flash capacity/profile.
8. Build and inspect bootloader/app linker maps, including IRAM headroom.
9. Test power removal at every erase/write/readback boundary on a sacrificial board.
10. Verify bootloader fallback to BOOT HUB and restore the original firmware/table from backup.

## 6. Interface requirements for the future flash adapter

The current `IBootRecordStorage` interface is intentionally abstract. A production adapter must additionally enforce:

- a compile-time or immutable mapping from logical slot 0/1 to two approved sector offsets;
- range checks against the dedicated partition and physical flash size;
- one erase operation affecting exactly one owned sector;
- bounded read/write operations for exactly one encoded record;
- a whole-erase-unit blank check for each logical slot, returning I/O errors separately from a non-blank result; bootstrap must fail closed if any byte in either sector is not erased;
- alignment and cache/encryption handling required by the chosen ESP-IDF API;
- no concurrent access from manager and bootloader contexts;
- readback through the same address mapping;
- explicit error propagation without retry loops that can erase the active copy.

Do not add raw offsets to the shared codec or boot policy. Physical layout belongs in the platform storage adapter and partition table.

## 7. Go / no-go gate

**GO for now:** continue host-side protocol work, documentation, static checks, and read-only bootloader inspection.

**NO-GO for now:** physical flash writes, partition-table migration, NVS truncation/reformat, use of `settings` or `littlefs` as raw sectors, OTA metadata mutation, and project handoff.

The gate changes only after the backup/restore, layout, power-loss, bootloader API, and recovery checks above have passed on a sacrificial ATS Mini board.
