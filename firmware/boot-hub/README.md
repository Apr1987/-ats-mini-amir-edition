# AMIR BOOT HUB firmware scaffold

This directory is the beginning of a standalone ESP-IDF application, separate from the receiver firmware. The receiver's existing Arduino build is the hardware reference, not a dependency of BOOT HUB.

## Current implementation

- Pure C++17 UI navigation model, host-testable without ESP32 hardware.
- Home menu, installed-project list, online catalogue list, project detail, install confirmation, and auto-start countdown model.
- Board profile constants for the ATS Mini V4 320x170 display and rotary encoder.
- Explicit OSPI / QSPI build selection through Kconfig.

## Not implemented yet

The scaffold does not initialize the physical display, encoder GPIOs, Wi-Fi, flash partitions, boot metadata storage, or project image loader. It does not launch or install firmware. Those hardware backends will be added behind interfaces after the target ESP-IDF version and exact board profile are pinned and tested.

## Build-system decision

See [BUILD_STRATEGY.md](BUILD_STRATEGY.md). The receiver currently builds with Arduino CLI and Arduino-ESP32 3.3.13. BOOT HUB remains a native ESP-IDF application and will not inherit Arduino runtime dependencies unless a measured hardware requirement justifies that change.

## Host-side UI model test

```powershell
cmake -S firmware/boot-hub/host-tests -B build/boot-hub-host
cmake --build build/boot-hub-host --parallel
ctest --test-dir build/boot-hub-host --output-on-failure
```

## ESP-IDF build

The native ESP-IDF build is not yet enabled in CI. Once the pinned toolchain and sdkconfig are validated:

```powershell
cd firmware/boot-hub
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

Select exactly one profile in menuconfig. This scaffold is not yet a flashable binary.
