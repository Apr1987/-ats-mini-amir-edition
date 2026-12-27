# AMIR BOOT HUB build strategy

Status: architecture decision recorded; target build not yet validated.

## Evidence from the receiver branch

The `amir-edition` branch builds the existing ATS Mini receiver with Arduino CLI:

- `ats-mini/sketch.yaml` pins Arduino-ESP32 platform **3.3.13**.
- Both OSPI and QSPI profiles target ESP32-S3.
- The receiver CI uses `arduino/compile-sketches@v1` and the same profile definitions.
- The current receiver FQBN explicitly selects **FlashSize=8M**. Do not silently change this while BOOT HUB is being developed.
- The partition table currently occupies the address range ending at `0x800000`.

The Arduino-ESP32 3.3.13 release describes itself as based on ESP-IDF **v5.5.6+**. This gives us a compatibility baseline, not proof that the current BOOT HUB sources compile against a particular IDF patch release.

## Decision

BOOT HUB will remain a **native ESP-IDF application**, separate from the receiver firmware.

Reasons:

1. Its job is boot management and project lifecycle control, so it should not depend on the receiver application or its Arduino runtime.
2. Current hardware adapters use native ESP-IDF APIs (`esp_wifi`, `esp_event`, `esp_netif`, GPIO and timer APIs).
3. Keeping the manager native avoids bringing the receiver's full Arduino library set into the manager image and helps control Flash, RAM, boot time and dependency surface.
4. The receiver's pinned Arduino-ESP32 release is used as a compatibility reference for the ESP-IDF family only.

Initial candidate baseline: ESP-IDF **5.5.6** for ESP32-S3. This is a candidate to validate in CI, not a claim that the BOOT HUB already builds on it. If the release/toolchain or adapter APIs require a later 5.5.x patch, record the exact tested patch and pin it. Do not use a floating `latest` toolchain.

## Required before hardware integration

- Pin the exact ESP-IDF release and toolchain/container digest used by CI.
- Add a committed `sdkconfig.defaults` with explicit ESP32-S3 and flash/PSRAM assumptions after checking both board profiles.
- Build both OSPI and QSPI profiles in CI.
- Capture compiler warnings and image size reports; set budgets for IRAM, DRAM, Flash and PSRAM.
- Verify that every enabled component is actually needed. Avoid pulling in Arduino libraries or unused drivers.
- Confirm the exact ATS Mini V4 PCB pin map before enabling display, encoder or flash writes.
- Keep the existing 8 MiB receiver partition map unchanged until a verified backup, flash-size confirmation and migration/recovery plan exist.

## Build validation gates

A green host test is not an ESP32 build. A BOOT HUB hardware release requires all of these gates:

1. Native ESP-IDF configure succeeds for ESP32-S3.
2. OSPI and QSPI compile successfully with the pinned toolchain.
3. Partition and image-size checks pass.
4. Bootloader/app image layout is reviewed against the actual device flash map.
5. Backup and recovery are verified before any write to a physical radio.

Until those gates pass, no BIN is considered flashable and no device flash operation is authorized.
