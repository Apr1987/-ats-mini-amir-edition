# AMIR BOOT HUB / ATS Mini Code-Reuse Audit

**Reviewed revision:** `d084880e2daf1fc2120603a95b9f42a2790a1917`  
**Scope:** Repository-level source reuse and ownership boundaries. This is a read-only architecture audit; it does not authorize flash, partition, OTA, or boot-handoff changes.

## Confirmed reuse

### Display hardware and graphics dependencies
- `firmware/boot-hub/main/app_main.cpp` includes the receiver's `Display.h` and constructs the same `LGFX` display object.
- BOOT HUB's CMake component compiles the receiver's `PersianArabicFont.cpp` directly.
- The display bus, panel identification, ST7789/GC9307 selection, GPIO handoff, and board pin configuration therefore remain owned by the receiver's hardware implementation.
- BOOT HUB keeps its own `LovyanGfxUiCanvas`, renderer, snapshot and page-controller layers. These are manager-specific presentation logic, not a second panel driver.

### Persian text
- BOOT HUB now compiles `ats-mini/PersianText.cpp` directly, with `AMIR_PERSIAN_TEXT_LOW_STACK=1`.
- Host tests compile the same source with the same definition.
- The previous `firmware/boot-hub/main/PersianText.cpp` copy was removed after identifying its lower-stack traversal as the meaningful difference. That traversal is retained behind the compile-time option; ATS Mini's default build path remains unchanged.
- This is a shared implementation with a build-time resource profile, not two maintained copies.

### Boot record protocol
- `boot_record_wire.c/.h` is the shared C wire-format and validation implementation.
- `FixedBootRecord` and `FixedBootControlStore` are the bounded, heap-free representations used by boot-critical code.
- The higher-level `BootRecord` uses `std::string` for manager-side policy/UI convenience. `boot_record.cpp` converts it to/from the fixed representation.
- `BootControlStore` is a compatibility/convenience wrapper over `FixedBootControlStore`; it delegates load/initialize/commit rather than implementing a second journal algorithm.
- `BootPolicy` remains manager-side policy logic. The bootloader-facing C wire helpers perform only bounded record transitions/validation.

## Explicit non-reuse boundaries

### Receiver settings and memory
- `ats-mini/Storage.h/.cpp` uses Arduino `Preferences` against the `settings` NVS partition.
- It stores settings, bands, memories, VFO slots, network settings and storage metadata in NVS namespaces. The same module mounts/formats the dedicated `littlefs` partition.
- `PageMemory.h` is a receiver web-panel HTML/JavaScript page for editing and importing/exporting radio memories. It is not a reusable boot-manager storage service.
- BOOT HUB must not call receiver NVS/LittleFS routines for its boot journal. The bootloader cannot safely assume the application Preferences/filesystem runtime, and those partitions already own live receiver data.

### Wi-Fi
- ATS Mini's Wi-Fi/web functionality is coupled to Arduino/receiver services and its web-panel model.
- BOOT HUB uses an ESP-IDF Wi-Fi driver and manager-specific service/UI interfaces. Reusing the receiver's complete Wi-Fi page/service stack would import unrelated dependencies and lifecycle assumptions.
- Reuse should be limited to small, genuinely platform-neutral helpers if a concrete duplicate is found.

## Storage safety gate
- No physical location for the two boot-control journal sectors has been approved.
- Do not use `settings`, `littlefs`, `otadata`, application slots, or `coredump` as a journal location.
- Keep the hardware storage adapter unconnected/read-only until a dedicated layout, full backup/restore, erase-unit ownership, migration plan, and power-loss tests are approved on a sacrificial board.

## Follow-up audit items
1. Inspect the remaining receiver-side Wi-Fi and settings helper boundaries for small platform-neutral utilities only; do not port whole receiver services.
2. Keep the display panel model tests separate from the real LovyanGFX panel driver because they serve different targets (Host model versus hardware).
3. Revisit dynamic/fixed record conversion only if measured code size or stack data shows a material cost. The current dynamic API delegates to the fixed implementation, so it is not a duplicate storage engine.
4. Verify OSPI and QSPI firmware builds after the shared Persian source change. Host success alone is not hardware-build validation.

## Change policy
Prefer existing implementation reuse. Add new code only for a demonstrated missing capability, and keep hardware writes, partition changes, OTA metadata mutation and actual project handoff behind explicit approval.
