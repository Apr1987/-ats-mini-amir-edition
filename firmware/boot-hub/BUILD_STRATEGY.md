# AMIR BOOT HUB build strategy

Status: native ESP-IDF CI is active. The latest historical successful baseline is
[52372918947](https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/52372918947)
on commit
[`16c5bf15`](https://github.com/Apr1987/-ats-mini-amir-edition/commit/16c5bf15ac241f4e9255ea73c61a38b62bda7c2e).
The current branch adds signed catalog refresh and package-integrity code. Its
first full compile reached the final image-size check, where a 1.13 MiB app
exceeded the default 1 MiB Factory partition. The source compiled; the failure
was the CI partition configuration, not a C++ compiler error.

## Evidence from the receiver branch

The `amir-edition` branch builds the existing ATS Mini receiver with Arduino CLI:

- `ats-mini/sketch.yaml` pins Arduino-ESP32 platform **3.3.13**.
- Both OSPI and QSPI profiles target ESP32-S3.
- The receiver CI uses `arduino/compile-sketches@v1` and the same profile definitions.
- The current receiver FQBN explicitly selects **FlashSize=8M**, matching the active receiver partition map. This is a software image/partition-layout setting, not a claim that the physical chip is only 8 MiB.
- The supplied 16 MiB backup decodes to the same receiver partition map ending at `0x800000`, with its upper 8 MiB erased. An independent owner-run read-only `esptool flash-id` probe on 2026-12-29 directly confirmed **16 MiB physical Flash** (manufacturer `0x46`, device `0x4018`) and **8 MiB AP_3v3 PSRAM**. The eFuse summary reports Quad Flash (four data lines).
- Physical Flash capacity is therefore confirmed as 16 MiB, while the active receiver partition table remains an 8 MiB layout ending at `0x800000`. Keep the existing 8 MiB build/partition configuration unchanged until a separately reviewed migration and recovery plan is approved. The Quad Flash fuse does not identify the PSRAM bus topology or prove that OSPI is the correct board profile.

The Arduino-ESP32 3.3.13 release describes itself as based on ESP-IDF **v5.5.6+**. This is a compatibility reference; BOOT HUB is independently built with native ESP-IDF 5.5.6.

## Decision

BOOT HUB remains a **native ESP-IDF application**, separate from the receiver firmware.

Reasons:

1. Its job is boot management and project lifecycle control, so it should not depend on the receiver application or its Arduino runtime.
2. Hardware adapters use native ESP-IDF APIs (`esp_wifi`, `esp_event`, `esp_netif`, GPIO and timer APIs).
3. Reusing the receiver's existing LovyanGFX display implementation avoids a second panel driver while keeping the receiver's Arduino runtime out of BOOT HUB.
4. The receiver's pinned Arduino-ESP32 release is used as a compatibility reference for the ESP-IDF family only.

## Native CI toolchain

The BOOT HUB CI uses the official Espressif ESP-IDF **v5.5.6** Docker image, pinned to its linux/amd64 manifest digest:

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

## Historical measured build baseline (before catalog integration)

Run **52372918947** completed successfully for both profiles.

| Metric | OSPI | QSPI |
|---|---:|---:|
| Application BIN | 862,240 bytes | 860,944 bytes |
| Factory app partition | 1,048,576 bytes | 1,048,576 bytes |
| Remaining Factory space | 186,336 bytes (17.8%) | 187,632 bytes (17.9%) |
| Bootloader BIN | 23,136 bytes | 23,136 bytes |
| Bootloader partition remaining | 30% | 30% |

The previous detailed size report measured IRAM at its configured limit in both profiles. Treat this as a strict engineering constraint. Do not add IRAM-resident code or dependencies without first identifying what can be removed or moved safely and rechecking linker placement. DIRAM linker-region usage is not a measurement of runtime free heap.

These are build outputs, not a declaration that the images are ready to flash. The current app connects LCD, encoder, UI, signed-catalog refresh, HTTPS package source, partition-backed project installation and registry read-back verification. Online installation remains disabled until a trusted URL and public key are provisioned. A Direct bootloader selector and shared boot-journal reader/writer now exist as a disabled prototype; no approved persistent partition layout, staged OTA0 adapter, full-device backup/restore or physically validated recovery path exists. The separate USB Serial/JTAG project-image backup/restore endpoint is implemented, but it is not a full-device recovery path.

## Current image-size and partition correction

The manager image at commit `746172624970239654ff1b81dde0691b178870fd`
was measured at `0x114dc0` bytes (about 1.13 MiB). The older default
single-Factory CI table allocated only 1 MiB, so the final ESP-IDF app-size
check correctly failed even though all C++ objects and the ELF link completed.

The primary OSPI/QSPI defaults now select the repository's existing
`ats-mini/partitions.csv` for CI validation. That table contains the current
3 MiB `app0` and `app1` OTA partitions. The workflow explicitly decodes the
generated partition binary and checks both labels, subtypes, offsets and
sizes. The receiver partition CSV itself is unchanged.

The experimental BOOT HUB 8 MiB and 16 MiB candidate tables remain separate.
Both candidates currently allocate a 3 MiB Factory app and a 1.25 MiB OTA0
rollback slot. The current manager image is about 1.18 MiB, so it fits both
slots with limited OTA0 headroom. The partition auditor now checks the supplied
manager image against both Factory and OTA0, and CI validates the actual 8 MiB
candidate rather than asserting an incorrect rejection. The 16 MiB candidate
relocates boot-control and project-pool offsets to preserve non-overlap and the
flash boundary. Both candidates remain non-production layouts and must not be
flashed. The active receiver partition table remains unchanged.

## Catalog runtime behavior

The current catalog path fetches signed catalog bytes asynchronously and
validates the detached signature before JSON decoding and transactional
repository replacement. Refresh retries use bounded exponential backoff
(30 seconds up to 15 minutes) after transient or invalid responses; the UI
task is not held in a network wait. Catalog display order is deterministic:
featured entries first, then descending publisher priority, with stable order
for ties. The path remains disabled until a trusted HTTPS endpoint and
out-of-band PEM public key are provisioned.

## Required before hardware integration and flashing

- Confirm the exact ATS Mini V4 PCB revision and physical pin map.
- Physical Flash capacity (16 MiB) and PSRAM capacity (8 MiB) are already confirmed by the read-only probe. Confirm the exact PCB revision and PSRAM bus wiring before choosing an OSPI/QSPI write-test profile; keep the active receiver partition map at 8 MiB until migration and recovery are separately approved.
- Capture compiler warnings and image-size reports; maintain explicit budgets for IRAM, DRAM, Flash, PSRAM and task stacks.
- Verify display, encoder and Wi-Fi behavior on the physical board.
- Keep the existing receiver partition map unchanged until a verified backup, flash-size confirmation and migration/recovery plan exist.

## Build validation gates

A green host test is not a hardware validation. A BOOT HUB hardware release requires all of these gates:

1. Native ESP-IDF configure succeeds for ESP32-S3.
2. OSPI and QSPI compile successfully with the pinned toolchain.
3. Partition and image-size checks pass.
4. Bootloader/app image layout is reviewed against the actual device flash map.
5. Display, encoder and Wi-Fi adapters are verified on the physical board.
6. Backup and recovery are verified before any write to a physical radio.

Until those gates pass, no BIN is considered flashable and no device flash operation is authorized.


## Latest compiler stack-usage measurement (run 52372918947)

The archived GCC `.su` reports for both OSPI and QSPI show:

| Function | OSPI | QSPI |
|---|---:|---:|
| `FixedBootControlStore::initialize()` | 912 bytes | 912 bytes |
| `FixedBootControlStore::commit()` | 912 bytes | 912 bytes |
| `FixedBootControlStore::readBoth()` | 480 bytes | 480 bytes |
| `FixedBootControlStore::load()` | 464 bytes | 464 bytes |

Compared with the previous successful report (1,136 bytes for each of `initialize()` and `commit()`), reusing the encoded 224-byte buffer for read-back reduced each compiler-reported static frame by exactly 224 bytes (19.7%). These are individual static frames, not a measurement of peak nested call-chain use or runtime task-stack headroom.

The generated `sdkconfig` files intentionally contain both `CONFIG_ESPTOOLPY_FLASHMODE_QIO=y` and `CONFIG_ESPTOOLPY_FLASHMODE=\"dio\"`. The CI workflow explicitly checks this combination and documents the ESP-IDF startup behavior: the bootloader is flashed/starts in DIO and switches the flash to QIO during startup. The application and bootloader image headers both encode DIO as their initial mode; this is not evidence that the final runtime remains in DIO. The profile therefore selects QIO operation while retaining the DIO startup path. This distinction is intentional in the current workflow, not an unresolved mismatch. Physical-board behavior remains untested.

The historical artifact's binary partition table was decoded directly: it used `nvs`, `phy_init` and a single 1 MiB `factory` app, with no `otadata`, `ota_0`, or project data-pool partition. That default table is no longer the intended primary profile configuration. The corrected profile build must be verified by the current CI run; neither old nor new CI artifacts are a physical-radio readout.
