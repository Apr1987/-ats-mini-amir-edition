# AMIR BOOT HUB Boot Control Protocol

**Status:** Host-side protocol model implemented; target bootloader integration is not implemented or hardware-validated.

## Goals

- BOOT HUB remains the normal entry point.
- Launching a receiver project is a one-shot request, never a permanent boot target.
- The request is durably consumed before handoff, so a reset returns to BOOT HUB rather than looping into the same project.
- Torn metadata writes leave at least one previous valid record.
- A project is not marked unhealthy merely because the device experienced a power-on, external reset, or ambiguous software reset.

## Record model

The current host model is in `tools/boot-hub/boot_control.py`. A record contains:

- Schema version
- Monotonic unsigned 64-bit sequence
- Preferred project ID
- Last known-good project ID
- One-shot launch request project ID
- Currently running project ID
- Consecutive fault count and the project ID to which that count belongs
- Project ID marked unhealthy after the configured fault threshold

The canonical JSON representation is used by the host model to demonstrate deterministic CRC32 calculation. The target firmware should use a fixed-size, versioned binary structure with explicit endianness and bounds checks; it should not parse arbitrary JSON in the second-stage bootloader.

A portable C++ codec now exists in `firmware/boot-hub/main/boot_record.hpp` and `boot_record.cpp`. Schema v1 is exactly 216 bytes, little-endian, with magic `ABH1`, schema and record-size fields, a uint64 sequence, four 32-byte project-ID fields, a 32-byte fault-project ID, a 32-byte unhealthy-project ID, a uint32 consecutive-fault count, and a CRC32 over bytes 0 through 211 stored at bytes 212 through 215. Project IDs are limited to 31 ASCII characters from letters, digits, dot, underscore and hyphen; empty IDs represent unset fields. The codec is portable host-testable C++ and is included in the ESP-IDF component, but no flash driver or bootloader caller is connected yet.

CRC32 detects accidental corruption, not malicious modification. Authenticity of executable images and catalogue metadata is a separate signature-verification responsibility.

## Redundant commit protocol

The target implementation must reserve two independently erasable metadata sectors (or two independently recoverable journal regions):

1. Read and validate both copies.
2. Select the newest valid sequence using wrap-safe sequence comparison.
3. Build the next record with sequence + 1.
4. Erase only the inactive/older region.
5. Write the new record and its integrity field.
6. Read it back and validate the full record.
7. Only then treat it as current. Keep the previous valid copy intact until a later commit needs its region.

If both copies are individually valid but have conflicting payloads at the same sequence, or their sequence distance is exactly half the uint64 range (where wrap-safe ordering is undefined), the host model refuses to choose either copy and requests manager recovery. The target implementation must preserve this fail-closed behavior rather than selecting a record arbitrarily.

A reset or power loss during erase/write must leave the other copy usable. The implementation must account for flash erase granularity, alignment, wear, and the actual bootloader-accessible flash APIs. The host model's two Python list entries are a simulation, not a physical flash driver.

## One-shot project launch

1. The manager validates that the requested project is installed, compatible with the detected board profile, and in an allowed state.
2. The manager commits `launch_request_project_id`.
3. On reset, the second-stage bootloader reads the newest valid record.
4. If the request is valid, the bootloader first commits a record with the request cleared and `running_project_id` set.
5. It then validates the target app image and hands off.
6. If the commit, image validation, or handoff preparation fails, the bootloader starts the manager/recovery path.
7. On the next reset, there is no pending one-shot request, so the default target is the manager.

This prevents a stale launch request from creating an endless reboot loop.

## Health and reset interpretation

Unmodified third-party receiver firmware cannot be assumed to call an AMIR-specific "boot OK" API. Therefore health classification is conservative:

- An explicit cooperative success acknowledgement, where supported, marks the project last-known-good and clears its consecutive fault count.
- A watchdog or panic reset while a project is recorded as running increments that project's fault count.
- Fault counts are scoped to a project; failures from project A must not make project B unhealthy.
- Power-on, external reset, and ambiguous software reset reasons clear the running marker but do not by themselves prove the project is defective.
- After the configured watchdog/panic threshold, BOOT HUB marks that project unhealthy and offers the user other projects or recovery.
- The manager itself must always remain independently bootable.

A future project SDK may expose an optional boot-success acknowledgement. It is not required for third-party projects to be listed or launched, and the manager must not claim strong health attestation for projects that do not support it.

## Bootloader boundary

The second-stage bootloader must remain small. It may validate metadata and image headers and perform the one-shot handoff, but it must not host the display UI, Wi-Fi, HTTPS catalogue, or download manager. Those functions belong to the separate BOOT HUB manager application partition.

The exact metadata storage API, partition label, image validation calls, reset-reason mapping, and jump routine must be implemented against the selected ESP-IDF version and tested on a sacrificial ATS Mini board before the user's device is touched.

## Native C++ record codec, redundant store and boot policy

The C++ codec validates size, magic, schema, CRC and project-ID fields before exposing a record. Its redundant-copy selector follows the same fail-closed sequence rules as the Python model: invalid copies lose to valid copies, conflicting equal-sequence records request recovery, and a half-range sequence difference is treated as ambiguous.

A host-testable `BootControlStore` now orchestrates two-slot commits through an abstract storage interface. It reads both records, refuses ambiguous metadata, requires the next sequence to increment exactly once, erases only the inactive slot, writes the new record, then reads it back and verifies it before reporting success. An erase, write or readback failure leaves the previously selected record intact in the host model. The interface is not yet connected to ESP-IDF flash APIs, and its tests do not prove physical flash behavior or second-stage bootloader integration. Initial bootstrap is permitted only when both metadata slots are byte-for-byte erased (`0xFF`); the initial sequence must be zero and the first record is written to slot zero and read back. If either slot contains invalid, torn or otherwise non-erased data and no valid record can be selected, initialization returns a recovery-required status and does not erase or overwrite anything. A second initialization after a valid record exists returns `AlreadyInitialized`. Both codec and store are exercised by native CMake/CTest targets in CI.

The portable C++ `BootPolicy` model now covers one-shot request consumption, launchability checks, stale-running-marker protection, per-project watchdog/panic fault counts, explicit cooperative success, unhealthy-project refusal/override, and preferred-project validation. It deliberately produces a proposed record only: the caller must increment the sequence and persist the record with `BootControlStore` before handing off. `IProjectAvailability::isLaunchable()` must check registry presence, board compatibility and executable-image metadata, not just a project label.

This C++ model still uses `std::string` and is not the final second-stage bootloader implementation. The bootloader path must use bounded fixed-size records and avoid heap allocation; no bootloader handoff or flash driver is implemented by this model.

## Host tests

The host model tests cover:

- CRC corruption and malformed record rejection
- Newest valid copy selection
- Conflicting equal-sequence records and half-range sequence ambiguity request recovery
- Invalid fault thresholds are rejected
- Interrupted write preserving the previous valid copy
- One-shot request consumption
- Missing project fallback
- Watchdog/panic fault threshold
- Per-project fault isolation
- Ambiguous reset not falsely marking a project unhealthy

Run with:

```powershell
python -m unittest discover -s tools/boot-hub/tests -v
```
