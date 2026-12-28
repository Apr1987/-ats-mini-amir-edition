# AMIR BOOT HUB Boot Control Protocol

**Status:** Schema 2 codec, host-side stores and policy model are implemented and CI-tested. The ESP-IDF flash backend and second-stage bootloader handoff are not integrated or hardware-validated. This document describes the current contract, not a flash-ready release.

## Goals

- BOOT HUB remains the normal entry point.
- A project launch is a one-shot request, never a permanent boot target.
- The request remains durable until the bootloader hook has validated the target and committed the running state.
- Torn metadata writes leave at least one previous valid record.
- Ambiguous reset causes do not automatically classify a project as unhealthy.
- The manager and its recovery path remain independently bootable.

## Record model

The Python model in `tools/boot-hub/boot_control.py` is a host-side reference, not the target wire format. The target uses the shared fixed-size C wire codec in `firmware/boot-hub/common/boot_record_wire.h` and `.c`; C++ wrappers expose manager-side and fixed-size APIs.

### Schema 2 wire format

- Magic: `ABH2`
- Schema: `2`
- Encoded size: **224 bytes**
- Integer encoding: little-endian
- Sequence: unsigned 64-bit
- Project ID capacity: six fields, 32 bytes each, at most 31 ASCII characters plus NUL
- Project ID alphabet: letters, digits, dot, underscore and hyphen
- Canonical IDs: a NUL terminator followed only by zero padding
- CRC32: standard reflected CRC-32, over bytes `[0, 220)`, stored at bytes `220..223`

| Byte range | Size | Field |
|---|---:|---|
| 0..3 | 4 | Magic `ABH2` |
| 4..5 | 2 | Schema |
| 6..7 | 2 | Record size |
| 8..15 | 8 | Sequence |
| 16 | 1 | Phase |
| 17 | 1 | Launch slot |
| 18..19 | 2 | Reserved, must be zero |
| 20..51 | 32 | Preferred project ID |
| 52..83 | 32 | Last-known-good project ID |
| 84..115 | 32 | Launch-request project ID |
| 116..147 | 32 | Running project ID |
| 148..179 | 32 | Fault project ID |
| 180..211 | 32 | Unhealthy project ID |
| 212..215 | 4 | Consecutive fault count |
| 216..219 | 4 | Reserved, must be zero |
| 220..223 | 4 | CRC32 |

The decoder rejects incorrect magic, schema, size, CRC, non-zero reserved bytes, malformed/non-canonical IDs, unknown phases, and inconsistent phase/slot/ID combinations. CRC32 detects accidental corruption; it does not authenticate metadata or executable images. Image and catalogue authenticity require a separate signature-verification design.

### Phase contract

| Phase | Launch slot | Launch request ID | Running ID | Meaning |
|---|---:|---|---|---|
| `IDLE` | `0xFF` | empty | empty | No project launch in progress |
| `REQUESTED` | `0` | non-empty | empty | Manager has durably requested a one-shot launch |
| `RUNNING` | `0` | empty | non-empty | Hook consumed the request and recorded the selected project |
| `RETURN_MANAGER` | `0xFF` | empty | non-empty | Project has cooperatively requested manager return; integration remains pending |

The launch slot is currently a logical primary-slot marker, not a physical partition number. A project ID must be resolved through a validated registry/partition mapping. Do not interpret this field as an OTA slot index.

## Redundant commit protocol

The target design requires two independently erasable 4 KiB sectors, or two equivalently isolated journal regions with proven power-loss behavior. Their physical offsets have **not** been selected.

1. Read both records without modifying flash.
2. Decode and validate both records.
3. Select the newest valid sequence using modular comparison.
4. Refuse conflicting payloads at equal sequence and the exactly-half-range sequence ambiguity.
5. Construct the next record with sequence + 1 (unsigned wrap from `UINT64_MAX` to zero is valid).
6. Erase only the inactive/older sector.
7. Write the encoded record using the selected ESP-IDF flash API and its alignment requirements.
8. Read back and fully decode/compare the record.
9. Only after successful verification may the caller treat the new record as committed. The other valid copy remains untouched until a later commit.

If both copies are invalid and either contains non-erased data, initialization must fail closed. Bootstrap is allowed only when both complete sectors are verified erased; it must never erase questionable evidence to make initialization succeed.

The host fake-storage tests validate logical ordering and failure handling. They do not prove physical erase-sector separation, power-loss behavior, flash encryption compatibility, or bootloader API safety.

## One-shot launch transaction

1. The manager validates the installed project, board profile, registry entry, image metadata, and target partition.
2. The manager persists a `REQUESTED` record. It does not clear the request or claim that the project is running.
3. On reset, the custom second-stage bootloader hook reads and validates the newest record.
4. The hook independently revalidates the requested project ID, registry-to-partition mapping, board compatibility, partition bounds, and executable image header. Manager-side validation is not trusted as a substitute.
5. Only after the target is validated does the hook persist `RUNNING` (request ID cleared, running ID set).
6. The hook then performs the pinned-ESP-IDF-specific app selection and handoff. The exact ordering relative to OTA metadata operations must be verified against ESP-IDF 5.5.6 before implementation; do not copy stock OTA behavior by assumption.
7. If metadata is ambiguous, the target is invalid, or the required commit fails, boot must fall back to BOOT HUB/recovery. It must not guess a project.
8. Because the request was consumed before handoff, the next reset does not replay the same launch request. The manager reconciles the recorded running project.

A reset after the `RUNNING` commit but before the project receives control is a recoverable interrupted launch. Reset-reason classification must remain conservative; it must not automatically count as a project watchdog/panic fault without evidence.

## Health and reset interpretation

Unmodified third-party receiver firmware cannot be assumed to call an AMIR-specific boot-success API.

- An explicit cooperative success acknowledgement, where supported, may mark the project last-known-good and clear its fault count.
- A watchdog or panic reset while a project is recorded as running increments that project's fault count.
- Fault counts are scoped to a project.
- Power-on, external reset, and ambiguous software reset reasons do not by themselves prove the project is defective.
- Once the configured threshold is reached, the manager may mark the project unhealthy and offer recovery or another project.
- Projects without a cooperative acknowledgement must not be presented as strongly health-attested.

## Current implementation boundaries

- `boot_record_wire.c/.h`: canonical Schema 2 codec, validation and sequence comparison.
- `boot_record_fixed.cpp/.hpp`: fixed-size, heap-free wrapper over the shared wire codec.
- `fixed_boot_control_store.cpp/.hpp`: fixed-size two-slot journal orchestration over `IBootRecordStorage`.
- `boot_record.cpp/.hpp` and `boot_control_store.cpp/.hpp`: manager-side C++ model/store.
- `boot_policy.cpp/.hpp`: manager-side policy model. Its `decide()` keeps `REQUESTED` durable and does not itself execute a boot.
- `bootloader_components/amir_boot_hooks/hooks.c`: currently a read-only partition/OTA diagnostic. It does not read the Schema 2 journal, write flash, or select a project.
- `app_main.cpp`: manager UI/hardware scaffold; it does not yet instantiate a physical boot-control storage backend.

The abstract `IBootRecordStorage` interface accepts logical slot numbers and 224-byte records. Its `isSlotErased()` operation must inspect the **entire physical erase unit** backing that logical slot and distinguish an I/O failure from a non-blank result. Checking only the 224-byte record is insufficient: stale or torn data in the unused tail of a sector must block bootstrap. The interface does not define physical offsets, erase-sector ownership, flash alignment, encryption handling, or locking. A hardware adapter must supply and enforce those guarantees.

## Storage decision

The current 8 MiB receiver partition table and the active use of the `settings` NVS partition are documented in [BOOT_CONTROL_STORAGE_DECISION.md](../firmware/boot-hub/BOOT_CONTROL_STORAGE_DECISION.md). No existing region is approved for raw boot-control sectors. Do not carve, format, or repurpose NVS/LittleFS/coredump storage as a shortcut.

## Bootloader boundary

The second-stage bootloader path must remain small, bounded, and allocation-free. It must not host display UI, Wi-Fi, HTTPS catalogue access, downloads, or project installation. Those belong in the manager application.

The selected ESP-IDF 5.5.6 bootloader APIs, flash read/write/erase behavior, reset-reason mapping, image validation, app selection, and handoff must be reviewed from the pinned source/build before coding. Bootloader code placement and IRAM budget must be checked in the linker map. No physical device is to be modified until a full backup and recovery path are proven on a sacrificial board.

## Host validation

The CI host targets exercise the shared wire codec, fixed and manager-side stores, boot policy, and their failure cases. A green host test or ESP-IDF compile does not prove physical flash safety or successful project handoff.

Run the host tests with:

```powershell
cmake -S firmware/boot-hub/host-tests -B build/boot-hub-host
cmake --build build/boot-hub-host --parallel
ctest --test-dir build/boot-hub-host --output-on-failure
```
