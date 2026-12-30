# AMIR BOOT HUB firmware

This directory contains a standalone native ESP-IDF application for ATS Mini V4. It is separate from the receiver firmware, but deliberately reuses the receiver's proven display implementation where practical.

## Implemented and build-validated

- Pure C++17 UI navigation model, host-testable without ESP32 hardware.
- Home menu, installed-project list, online catalogue list, project detail, install confirmation and auto-start countdown model.
- Shared OSPI / QSPI board-profile selection and ATS Mini V4 display/encoder pin definitions.
- Display startup path reuses the existing `LGFX` implementation from `ats-mini/Display.h`, including its panel identification and ATS Mini-specific ST7789 / GC9307 handling.
- `app_main()` initializes the LCD, selects landscape orientation, clears the panel, enables the backlight and connects `LovyanGfxUiCanvas` to `RenderedUiDisplay`. Serial UI is the fallback if LCD initialization fails.
- `app_main()` initializes `EspIdfEncoderInput` and runs `UiRuntime::step()` on a 5 ms loop. The encoder adapter uses GPIO polling, not interrupts.
- Wi-Fi service, ESP-IDF driver and Wi-Fi UI are connected to the runtime. Credential storage is currently session-only and does not persist credentials.
- Internal RAM and PSRAM heap telemetry at application startup.
- Host-side tests for UI, localization, Persian text, keyboard, encoder logic, Wi-Fi service, boot records, heap-free fixed boot-record codec, boot policy, redundant-store bootstrap and display metadata.
- Native ESP-IDF 5.5.6 CI passed on commit `91d1f9821f8ff79ca281315cd112d25df2d11fa4` (workflow run [52702157369](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/52702157369)). The run completed the OSPI, QSPI, Direct compile-only and rollback-candidate build profiles, host-side tests, standalone ATS Mini suites and partition audits. The rollback candidate audit still emits a deliberate review warning because its experimental table contains a Factory app: before any deployment, independently verify that the Factory image is the BOOT HUB manager and that OTA selection preserves the intended rollback state. CI success proves compilation and static/host validation only; it does not authorize flashing or prove physical recovery. The exact CI-built partition table and rollback configuration are recorded in [BOOT_CHAIN_DESIGN.md](BOOT_CHAIN_DESIGN.md).

See [ATS_MINI_BACKUP_FORENSIC_BASELINE.md](ATS_MINI_BACKUP_FORENSIC_BASELINE.md) for the byte-verified receiver backup and partition baseline. See [BUILD_STRATEGY.md](BUILD_STRATEGY.md) and [RESOURCE_BUDGET.md](RESOURCE_BUDGET.md) for build and resource constraints. See [CATALOG_KEY_MANAGEMENT.md](CATALOG_KEY_MANAGEMENT.md) for the RSA-3072 catalog signing key workflow and key-separation rules. See [HARDWARE_TEST_ENTRY_CHECKLIST.md](HARDWARE_TEST_ENTRY_CHECKLIST.md) for the exact software-to-hardware gates and [READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md](READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md) for the measured 16 MiB Flash / 8 MiB PSRAM and eFuse security baseline. The source-verified ESP-IDF RSA signature-validation call chain and remaining trust gates are recorded in [DIRECT_EXECUTION_TRUST_CHAIN.md](DIRECT_EXECUTION_TRUST_CHAIN.md).

## Integrated but not yet physically verified

- LCD initialization, panel-ID detection, backlight enable and rendered UI path.
- Encoder GPIO initialization, quadrature decoding, button timing and UI event loop.
- Wi-Fi adapter lifecycle and UI behavior on the actual board.
- Panel orientation, colors, backlight polarity, encoder direction and button behavior on the exact PCB revision.

The current display path intentionally reuses the existing receiver `LGFX` driver. A second native I80 display implementation is not being developed in parallel unless physical testing demonstrates a concrete incompatibility.

Hardware validation procedures are documented in [DISPLAY_HARDWARE_VALIDATION.md](DISPLAY_HARDWARE_VALIDATION.md), [ENCODER_HARDWARE_VALIDATION.md](ENCODER_HARDWARE_VALIDATION.md) and [WIFI_HARDWARE_VALIDATION.md](WIFI_HARDWARE_VALIDATION.md).

## Implemented prototypes, deliberate limits and remaining gates

- Secure persistent Wi-Fi credential storage.
- Production deployment of the boot-control journal. The ESP-IDF application adapter and second-stage bootloader prototype reader/writer are implemented and compiled, but the optional bootctl partition exists only in experimental candidate tables. The manager initializes it only when both sectors are confirmed blank; no active receiver partition table provisions it.
- Production project hand-off. The bootloader hook reads the shared journal, validates the requested registry entry, verifies the signed app and exact stored-image SHA-256, writes RUNNING to the alternate journal sector and can load the exact project-pool extent. This prototype is connected to bootloader_after_init but remains disabled by default and has not been physically tested.
- Project installation into the persistent project pool, bounded flash writes, and read-back digest verification are implemented, but online installation remains disabled until a production catalog trust root and signed release are provisioned.
- Signed online catalog refresh requires schema v2 with a positive authenticated uint64 sequence. The exact signed-document SHA-256 and sequence are persisted in the isolated `amir_catalog` namespace of the explicitly labelled `nvs` partition; lower sequences and same-sequence/different-document catalogs are rejected. The separate `settings` partition is not used. This protects against network replay while NVS state remains intact, not against complete flash-image rollback; see [ADR-0003](ADR-0003-catalog-anti-rollback.md).
- The Direct project-image selector is implemented and compile-checked. It verifies ESP-IDF RSA signed-app authenticity and the registry-bound SHA-256 of the exact project-pool bytes. It requires explicit Kconfig opt-in plus signed-app validation, boot and update gates; Kconfig defaults to disabled. The manager derives readiness from those gates, the boot journal and a reconstructed project pool. Standard and compile-only profiles remain fail-closed. No production signing policy has been provisioned and no physical project launch has been proven, so end-to-end execution remains disabled.
- Generic project packages must call `BootControlService::confirmProjectHealthy(project_id)` only after their own startup checks pass. This commits a project-scoped `RETURN_MANAGER` acknowledgement; the manager then records last-known-good. Projects that do not integrate this handshake are not automatically considered healthy.
- Device USB Serial/JTAG project-image backup export is implemented as a bounded background service. It verifies the complete image read from `project_pool` against the registry SHA-256 before streaming an AMIRBKP1 envelope to the host. The host client validates envelope schema, requested project identity, version format and digest, and publishes without overwriting an existing file.
- Device project-image restore requires an exact match to the currently trusted signed catalog (project ID, version, board, image size and digest), streams the image through the existing package verifier and transactional installer, verifies flash read-back, and acknowledges commit only after durable registry publication. Restoring the exact same version/digest already installed is rejected before flash writes; uninstall it first for same-release recovery. The host-only verifier-gated archive model remains available under `tools/boot-hub/backup_restore.py`.

The ESP-IDF application-side `EspPartitionBootRecordStorage` adapter is compiled and connected to `BootControlStore` / `BootControlService`. If an optional `bootctl` partition is present, `app_main()` loads it, initializes it only when both sectors are completely erased, cancels stale REQUESTED records, and reconciles RUNNING / RETURN_MANAGER state. These operations can write only inside that separately provisioned partition. The current receiver partition table has no `bootctl` partition, and the experimental candidate tables are not selected by the build or runtime.

The boot policy, fixed-size shared C wire codec and redundant-store logic are implemented and host-tested. The codec is also used by the second-stage bootloader selector. The hook is connected, but Direct execution remains disabled until production trust configuration and hardware recovery proof are complete. The staged ESP-IDF OTA adapter/handoff is not integrated; the host-only staged model is not device functionality.

## USB project-image backup (not a full-flash recovery image)

This protocol exports or restores one installed project image, not the complete device flash. It does not include the bootloader, partition table, NVS, OTA metadata, settings, LittleFS or coredump. It must not be used as the sole recovery artifact for partition migration or boot-manager deployment.

With matching firmware running and USB Serial/JTAG not selected as the ESP-IDF console, install the host dependency and request a project backup:

```powershell
python -m pip install pyserial
python tools/boot-hub/usb_backup_client.py --port COM5 backup --project-id radio --output radio.amirbkp
python tools/boot-hub/usb_backup_client.py --port COM5 restore --input radio.amirbkp
```

Replace `COM5` and `radio` with the detected serial port and installed project ID. Backup export is read-only. Restore is accepted only when the backup metadata matches the current signed catalog and is committed through the normal verifier and registry transaction. Restoring the exact already-installed release is rejected without modifying flash.

## Safety boundary

The current application is a hardware bring-up shell, not a flashable boot-manager release. No production flash writes, partition migration or project-image execution are enabled. The owner's read-only probe has confirmed 16 MiB physical Flash and 8 MiB PSRAM; the receiver partition map remains the existing 8 MiB layout. The OSPI profile denotes the F4R8 memory configuration (Quad Flash plus Octal PSRAM), not Octal Flash. The Flash eFuse's Quad setting is therefore consistent with the OSPI profile, but does not independently prove the PSRAM bus wiring. Keep the receiver partition map unchanged until PCB revision, memory wiring, backup/restore and a complete recovery path have been verified on sacrificial hardware.

## Build-system decision

BOOT HUB remains a native ESP-IDF application. It reuses the receiver's display driver source but does not bring in the receiver's Arduino runtime.

## Host-side tests

```powershell
cmake -S firmware/boot-hub/host-tests -B build/boot-hub-host
cmake --build build/boot-hub-host --parallel
ctest --test-dir build/boot-hub-host --output-on-failure
```

## ESP-IDF build

Use the pinned ESP-IDF v5.5.6 environment used by CI:

```powershell
cd firmware/boot-hub
idf.py set-target esp32s3
idf.py -D SDKCONFIG_DEFAULTS=sdkconfig.ospi.defaults build
```

For QSPI, use `sdkconfig.qspi.defaults` instead. Select exactly one profile. These build outputs are not yet authorized for flashing to a physical radio.

## Windows radio service and recovery utility

The companion Windows utility is maintained under `tools/boot-hub`.
See [RADIO_RESCUE_WINDOWS.md](../../tools/boot-hub/RADIO_RESCUE_WINDOWS.md).
It provides read-only Flash identification, full 16 MiB raw backup, SHA-256
verification, guarded full-image restore and read-only ESP-IDF partition-table
inspection (including optional table MD5 verification, alignment, overlap and
flash-bound checks). The partition report reads the backup file only. The BOOT HUB installation action
is deliberately blocked until the production partition layout and recovery
package are validated. Host-side implementation does not count as a physical
recovery test.


## Power management

- Restart Radio performs an ESP32 software restart; it is not a physical power cut.
- Low-Power Shutdown mutes audio, disables the amplifier, receiver LDO and LCD backlight, then enters ESP32-S3 deep sleep. The output GPIO states are held across sleep and released at startup; GPIO21 is the active-low encoder wake input.
- Return to BOOT HUB navigates to the manager home screen and does not reboot the device.
- Emergency Restart currently uses the same ESP-IDF software-reset primitive as Restart Radio; it is not an independent hardware reset path.
- Auto-shutdown selection is session-only and resets after a reboot. Physical wake, output hold, and power-rail behavior still require board-level validation.
