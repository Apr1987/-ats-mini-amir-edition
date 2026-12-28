# AMIR BOOT HUB / ATS Mini Code-Reuse Audit

**Reviewed implementation revision:** `9303c2ce982bd42e3eb2d43f60b174e498bcbcb1`  
**Scope:** Repository-level source reuse and ownership boundaries. This is a read-only architecture audit; it does not authorize flash, partition, OTA, or boot-handoff changes.

## Confirmed reuse

### Display hardware and graphics dependencies
- `firmware/boot-hub/main/app_main.cpp` includes the receiver's `Display.h` and constructs the same `LGFX` display object.
- BOOT HUB's CMake component compiles the receiver's `PersianArabicFont.cpp` directly.
- The active display bus, panel identification, ST7789/GC9307 selection, GPIO handoff, and board pin configuration therefore remain owned by the receiver's hardware implementation.
- BOOT HUB keeps its own `LovyanGfxUiCanvas`, renderer, snapshot and page-controller layers. These are manager-specific presentation logic, not a second active panel driver.

### Persian text
- BOOT HUB compiles `ats-mini/PersianText.cpp` directly, with `AMIR_PERSIAN_TEXT_LOW_STACK=1`.
- Host tests compile the same source with the same definition.
- The previous `firmware/boot-hub/main/PersianText.cpp` copy was removed after identifying its lower-stack traversal as the meaningful difference. That traversal is retained behind the compile-time option; ATS Mini's default build path remains unchanged.
- This is a shared implementation with a build-time resource profile, not two maintained copies.

### Boot record protocol
- `boot_record_wire.c/.h` is the shared C wire-format and validation implementation.
- `FixedBootRecord` and `FixedBootControlStore` are the bounded, heap-free representations intended for boot-critical code.
- The higher-level `BootRecord` uses `std::string` for manager-side policy/UI convenience. `boot_record.cpp` converts it to/from the fixed representation.
- `BootControlStore` is a compatibility/convenience wrapper over `FixedBootControlStore`; it delegates load/initialize/commit rather than implementing a second journal algorithm.
- `BootPolicy` remains manager-side policy logic. The bootloader-facing C wire helpers perform only bounded record transitions/validation.

### Catalog memory model
- `CatalogRepository` stores compact `CatalogProjectSummary` entries; detail strings are a separate on-demand structure.
- `UiController::setCatalogProjects()` moves only ID/name/version and scalar compatibility fields into summaries. It does not retain the incoming `ProjectInfo` vector as a second catalog copy.
- `snapshot()` creates only the five visible rows, rather than formatting the entire catalog on every draw.
- Host tests cover a 1,000-entry catalog, selection preservation across featured sorting, lazy detail-provider calls, and an ingestion allocation guard for already ordered summaries.
- The 512 KiB allocation ceiling in `catalog_memory_tests.cpp` is explicitly a Host-side guardrail, not an ESP32 heap measurement.

### Wi-Fi and credential ownership
- ATS Mini's `Network.cpp` is an Arduino-level receiver network state machine. It supports station/AP/AP+station modes, up to three saved networks, hidden-SSID probing, retry/ranking, mDNS, HTTP services and SNTP. Its credentials and scan preferences are read from/written to the receiver's `settings` NVS partition through `Preferences`.
- BOOT HUB's `EspIdfWifiDriver` is a narrower ESP-IDF station adapter. It performs asynchronous scans, reports a connection only after DHCP supplies a non-zero IPv4 address, and explicitly sets `wifi_init_config_t::nvs_enable = false`.
- BOOT HUB's UI issues `connectTemporary()`, not persistent `connect()`. The firmware currently supplies `SessionOnlyCredentialStore`, whose save/load/erase methods deliberately return false. This is an intentional no-persistence boundary, not a missing call to ATS Mini's Preferences code.
- The host Wi-Fi service tests verify temporary connections do not call credential storage, persistent service behavior through a fake store, DHCP-gated connection state, timeout, forget and reconnect. These tests do not exercise ESP-IDF hardware or the firmware's concrete session-only store.
- Do not reuse ATS Mini's network state machine or credential persistence in BOOT HUB unless a separately approved product requirement calls for it. In particular, do not point BOOT HUB credentials at the receiver's `settings` partition.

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

### Display test model versus hardware
- `display_panel.cpp` is included in `host-tests/CMakeLists.txt` to test pure ID normalization, controller selection and panel command tables. It is not included in the ESP-IDF `main/CMakeLists.txt`.
- `display_id_reader.cpp` is also absent from the ESP-IDF component source list and from the Host model library. The active runtime instead calls `lcd.init()` on the shared ATS Mini `LGFX` driver.
- These files therefore do not form a second active hardware path in the current firmware target. The pure Host model is useful for deterministic tests, but its command tables can drift from the real driver. Keep it test-only unless a future test can compare it against a single shared source of truth.
- Do not wire `probeDisplayId()` into startup as a shortcut: it configures the physical LCD GPIO bus and reset/backlight pins itself. Any future use requires a deliberate ownership/handoff review against LovyanGFX's bus lifecycle.

### Catalog detail provider
- `ICatalogDetailsProvider` and `CatalogRepository::loadDetails()` provide a lazy-loading seam and are covered by a fake-provider Host test.
- No concrete provider is currently registered in the firmware target, and the current detail page renders project name/actions rather than loading remote detail metadata.
- Treat this as an extension point, not as a working online detail-fetch feature. Do not add a parallel provider until the catalog transport/cache design is selected.

## Storage safety gate
- No physical location for the two boot-control journal sectors has been approved.
- Do not use `settings`, `littlefs`, `otadata`, application slots, or `coredump` as a journal location.
- Keep the hardware storage adapter unconnected/read-only until a dedicated layout, full backup/restore, erase-unit ownership, migration plan, and power-loss tests are approved on a sacrificial board.

## Follow-up audit items
1. Inspect remaining receiver-side Wi-Fi and settings helper boundaries for small platform-neutral utilities only; do not port whole receiver services.
2. Keep the display panel model tests separate from the real LovyanGFX panel driver; consider a shared declarative source only if it can avoid target dependencies and prevent table drift.
3. Revisit dynamic/fixed record conversion only if measured code size or stack data shows a material cost. The current dynamic API delegates to the fixed implementation, so it is not a duplicate storage engine.
4. Verify OSPI and QSPI firmware builds after the shared Persian source change. Host success alone is not hardware-build validation.
5. Measure catalog ingestion, refresh and redraw heap behavior on the actual ESP32-S3 profiles before setting device-level memory budgets.

## Change policy
Prefer existing implementation reuse. Add new code only for a demonstrated missing capability, and keep hardware writes, partition changes, OTA metadata mutation and actual project handoff behind explicit approval.

## Follow-up: concrete journal adapter status (2026-12-29)

A current-head source inspection refines the earlier phrase “hardware storage adapter unconnected/read-only”:

- `EspPartitionBootRecordStorage` is implemented in `main/esp_partition_boot_record_storage.cpp/.hpp` and is compiled into the BOOT HUB application component. It accepts only a data partition with subtype `0x41`, label `bootctl`, 4 KiB-aligned address, and exactly 8 KiB capacity. It exposes two independently erasable 4 KiB slots and checks blank state across each complete sector using a bounded 128-byte buffer.
- `app_main.cpp` discovers only that exact `bootctl` partition, constructs the adapter/store/service, and calls only `BootControlService::load()`. It does not call initialize, commit, erase, write, requestLaunch, reconcilePreviousRun, or decide. If the partition is absent, the journal remains inactive.
- The current receiver partition table has no such `bootctl` partition. No approved physical layout exists. Therefore the concrete ESP-IDF application adapter exists, but its write path is not connected to runtime behavior and is not authorized for device use.
- This adapter is not evidence of a second-stage bootloader storage implementation. The manager/bootloader shared boundary remains the fixed C wire codec; a bootloader-side physical reader/writer and handoff are still separate integration work.
- The UI runtime is also intentionally fail-closed: `app_main.cpp` does not supply an `IUiCommandHandler`, so command requests are consumed and reported unavailable. No verified installed-project provider currently populates `UiController::setInstalledProjects()`.

Do not treat the existence of the adapter as approval to create the partition, invoke its write methods, or connect project launch commands. The existing backup/restore, flash-geometry, migration, power-loss and recovery gates remain unchanged.
