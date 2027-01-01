# AMIR EDITION Standard ATS Mini Build

This branch builds AMIR EDITION as a normal ATS Mini firmware. It does not enable the Diamond-safe compile profile.

## Standard partition layout

The build uses the repository's standard ATS Mini partition table at `ats-mini/partitions.csv`:

| Partition | Offset | Size |
|---|---:|---:|
| NVS | `0x9000` | `0x5000` |
| OTA data | `0xE000` | `0x2000` |
| App 0 | `0x10000` | `0x300000` |
| App 1 | `0x310000` | `0x300000` |
| LittleFS | `0x610000` | `0x1D0000` |
| Settings | `0x7E0000` | `0x10000` |
| Core dump | `0x7F0000` | `0x10000` |

For the ATS Mini V4 OSPI target, the physical flash setting is 16 MiB while this standard ATS Mini partition table occupies the lower 8 MiB. The build does not substitute a Diamond partition map.

## Outputs

The Build Firmware workflow creates two distinct deliverables per board profile:

1. **Full firmware package ZIP**: the compiled application plus the standard bootloader, partition table, `boot_app0.bin`, and changelog. This is the complete standard firmware package.
2. **Application-only APP/OTA BIN**: the raw `ats-mini.ino.bin` application image, without bootloader or partition table. This is the standard app image for an app-slot/OTA-style installer.

The workflow validates the ATS Mini application metadata marker at byte offset 288 and uploads both artifacts to the GitHub Actions run. A GitHub Release is created only when the release workflow is explicitly dispatched or a version tag is pushed.

## Build profiles

- ATS Mini V4 OSPI: 16 MiB Flash, OPI PSRAM, standard ATS Mini partition table.
- ATS Mini QSPI: 8 MiB Flash, standard ATS Mini partition table.
- LilyGO T-Embed: 8 MiB Flash, its own board profile.

No Diamond-specific compile define is enabled on this branch.
