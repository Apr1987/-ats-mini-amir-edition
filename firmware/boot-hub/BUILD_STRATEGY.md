# AMIR BOOT HUB build strategy

Status: native ESP-IDF CI is active. Both ATS Mini ESP32-S3 profiles passed the
pinned ESP-IDF 5.5.6 build on commit
[`cb9a5738`](https://github.com/Apr1987/-ats-mini-amir-edition/commit/cb9a5738f34b653fbacb8e186d927cb180dae9f9).

## Evidence from the receiver branch

The `amir-edition` branch builds the existing ATS Mini receiver with Arduino CLI:

- `ats-mini/sketch.yaml` pins Arduino-ESP32 platform **3.3.13**.
- Both OSPI and QSPI profiles target ESP32-S3.
- The receiver CI uses `arduino/compile-sketches@v1` and the same profile definitions.
- The current receiver FQBN explicitly selects **FlashSize=8M**. Do not silently
  change this while BOOT HUB is being developed.
- The receiver partition table currently occupies the address range ending at
  `0x800000`.

The Arduino-ESP32 3.3.13 release describes itself as based on ESP-IDF **v5.5.6+**.
This is a compatibility reference; BOOT HUB is independently built with native
ESP-IDF 5.5.6.

## Decision

BOOT HUB remains a **native ESP-IDF application**, separate from the receiver
firmware.

Reasons:

1. Its job is boot management and project lifecycle control, so it should not
   depend on the receiver application or its Arduino runtime.
2. Current hardware adapters use native ESP-IDF APIs (`esp_wifi`, `esp_event`,
   `esp_netif`, GPIO and timer APIs).
3. Keeping the manager native avoids bringing the receiver's full Arduino
   library set into the manager image and helps control Flash, RAM, boot time
   and dependency surface.
4. The receiver's pinned Arduino-ESP32 release is used as a compatibility
   reference for the ESP-IDF family only.

## Native CI toolchain

The BOOT HUB CI uses the official Espressif ESP-IDF **v5.5.6** Docker image,
pinned to its linux/amd64 manifest digest:

`espressif/idf@sha256:851f136a2c09cf17c13e952b9975606d7d1050be1480b1fd82c7ea4bce78cfb3`

The CI builds two separate ESP32-S3 configurations:

- `sdkconfig.ospi.defaults`: OSPI PSRAM mode, Octal at 40 MHz.
- `sdkconfig.qspi.defaults`: QSPI PSRAM mode, Quad at 80 MHz.

Both profiles currently validate these build settings:

- 8 MiB configured Flash, QIO, 80 MHz Flash clock.
- 80 MHz CPU.
- PSRAM enabled with capability allocation.
- FreeRTOS task stacks kept out of external RAM.
- Separate OSPI and QSPI board-profile compile definitions.

The successful CI run is
[52192100564](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/52192100564).
The application BIN sizes reported by that run were:

| Profile | BIN size |
|---|---:|
| OSPI | 206,784 bytes |
| QSPI | 205,488 bytes |

These are build outputs, not a declaration that the images are ready to flash.
The current app is still a compile-validation target: the complete boot chain,
verified partition layout, persistent boot-control backend, project loader and
recovery path are not implemented.

## Required before hardware integration

- Confirm the exact ATS Mini V4 PCB revision and physical pin map before
  enabling display, encoder or flash writes.
- Confirm Flash and PSRAM modes against the actual device; keep the known
  receiver baseline at 8 MiB until physical capacity is independently read.
- Capture compiler warnings and image-size reports; maintain explicit budgets
  for IRAM, DRAM, Flash, PSRAM and task stacks.
- Verify that every enabled component is needed. Avoid pulling in Arduino
  libraries or unused drivers.
- Keep the existing receiver partition map unchanged until a verified backup,
  flash-size confirmation and migration/recovery plan exist.

## Build validation gates

A green host test is not an ESP32 build. A BOOT HUB hardware release requires
all of these gates:

1. Native ESP-IDF configure succeeds for ESP32-S3.
2. OSPI and QSPI compile successfully with the pinned toolchain.
3. Partition and image-size checks pass.
4. Bootloader/app image layout is reviewed against the actual device flash map.
5. Display, encoder and Wi-Fi adapters are verified on the physical board.
6. Backup and recovery are verified before any write to a physical radio.

Until those gates pass, no BIN is considered flashable and no device flash
operation is authorized.
