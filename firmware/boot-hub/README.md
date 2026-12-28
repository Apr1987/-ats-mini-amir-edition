# AMIR BOOT HUB firmware scaffold

This directory contains a standalone ESP-IDF application, separate from the
receiver firmware. The receiver's Arduino build is the hardware reference, not
a runtime dependency of BOOT HUB.

## Implemented and build-validated

- Pure C++17 UI navigation model, host-testable without ESP32 hardware.
- Home menu, installed-project list, online catalogue list, project detail,
  install confirmation and auto-start countdown model.
- Board profile constants for the ATS Mini V4 320 x 170 display and rotary encoder.
- Explicit OSPI / QSPI build selection through Kconfig.
- Platform-neutral display-controller ID recognition.
- ESP-IDF encoder and Wi-Fi adapters compile with the native target build.
- Internal RAM and PSRAM heap telemetry at application startup.
- Host-side tests for UI, localization, Persian text, keyboard, encoder logic,
  Wi-Fi service, boot records, heap-free fixed boot-record codec, boot policy, redundant-store bootstrap and display metadata.
- Native ESP-IDF 5.5.6 CI builds both OSPI and QSPI profiles successfully.

See [BUILD_STRATEGY.md](BUILD_STRATEGY.md) and
[RESOURCE_BUDGET.md](RESOURCE_BUDGET.md) for build and resource constraints.

## Not integrated or hardware-verified yet

- The physical parallel display transport and its controller initialization.
- Encoder GPIO adapter initialization and connection to the UI runtime.
- Wi-Fi adapter lifecycle and asynchronous UI operations.
- Secure persistent Wi-Fi credential storage.
- Flash partition backend, boot-control storage and project image loader.
- Boot policy model is implemented and host-tested; integration with the
  flash store, second-stage bootloader, trial launch and hardware rollback remains pending.
- Verified backup/recovery workflow for the actual radio.

The display bring-up plan and required board checks are documented in
[DISPLAY_HARDWARE_VALIDATION.md](DISPLAY_HARDWARE_VALIDATION.md).
The encoder and Wi-Fi hardware checks are documented in their respective
validation files.

## Build-system decision

BOOT HUB remains a native ESP-IDF application and does not inherit Arduino
runtime dependencies unless a measured hardware requirement justifies that
change.

## Host-side UI model test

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

For QSPI, use `sdkconfig.qspi.defaults` instead. Select exactly one profile.
These build outputs are not yet authorized for flashing to a physical radio.
