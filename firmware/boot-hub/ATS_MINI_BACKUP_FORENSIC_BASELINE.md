# ATS Mini V4 backup forensic baseline

Date of analysis: 2026-12-29

## Source artifact and integrity

The user-provided ZIP archive contains exactly one file:

- `original-atsmini-backup-2026-12-24T10-48-30.bin`
- Raw image length: 16,777,216 bytes (16 MiB)
- ZIP integrity test: passed (no corrupt member)
- Raw image SHA-256: `29af3224e8522244242d39d5215db46b97082d9f565661863f0078fdd3afac2b`
- Raw image CRC32: `5de2adab`

The raw image CRC32 matches the CRC reported for the previously supplied RAR payload. Renaming the file inside the archive does not alter its bytes.

## Partition table decoded from 0x8000

The ESP partition-table magic is present and the seven entries below decode cleanly. The end marker is `0xebeb`; the following MD5 matches the first 0xe0 bytes of partition entries, so the apparent eighth "entry" is not a partition.

| Label | Type | Subtype | Offset | Size |
| --- | ---: | ---: | ---: | ---: |
| nvs | 0x01 | 0x02 | 0x009000 | 0x005000 (20 KiB) |
| otadata | 0x01 | 0x00 | 0x00e000 | 0x002000 (8 KiB) |
| app0 | 0x00 | 0x10 | 0x010000 | 0x300000 (3 MiB) |
| app1 | 0x00 | 0x11 | 0x310000 | 0x300000 (3 MiB) |
| littlefs | 0x01 | 0x83 | 0x610000 | 0x1d0000 (1.8125 MiB) |
| settings | 0x01 | 0x02 | 0x7e0000 | 0x010000 (64 KiB) |
| coredump | 0x01 | 0x03 | 0x7f0000 | 0x010000 (64 KiB) |

The listed regions end at 0x800000 (8 MiB). Every byte from 0x800000 through 0xffffff in this 16 MiB file is 0xff.

## What this proves, and what it does not

1. This is a structurally valid 16 MiB raw backup file.
2. The decoded receiver partition map occupies the lower 8 MiB only.
3. The upper 8 MiB of the supplied file is entirely erased (0xff).
4. **This does not prove that the physical flash chip is 16 MiB.** The backup process may have emitted or padded a 16 MiB image from an 8 MiB device. Physical capacity must be established from the flash JEDEC ID / on-device flash-size query, or by validating the backup tool's read procedure. Do not select or flash a 16 MiB partition table based on file length alone.
5. The existing active layout has no `bootctl` or `project_pool` partition. BOOT HUB must therefore remain non-deployable on this layout, and no migration or write to the receiver is authorized.

## Application image metadata

An ESP-IDF application descriptor is present at raw offset 0x10020. Its descriptor reports:

- Project name: `arduino-lib-builder`
- Build date: `Nov 15 2026`
- ESP-IDF version string: `v5.5.6-436-ga45de8ccca1`
- Descriptor version field: `c26041d`

The descriptor version field is not sufficient evidence for the user-facing ATS firmware release (for example, v2.33). Do not label it as the firmware release without corroboration from the application's own version metadata.

## BOOT HUB implications

- Preserve the current receiver partition table as the known baseline.
- Treat the proposed 16 MiB BOOT HUB layout as a candidate only, pending physical flash-capacity confirmation.
- Keep Direct execution disabled until the exact board flash mapping, image placement, bootloader behavior, signing policy and recovery path are proven.
- Keep staged execution bounded by the actual OTA slot size. The current receiver OTA slots are 3 MiB each, but the BOOT HUB experimental layout's OTA0 size and project pool must be evaluated separately.
- A full-image backup is useful as a recovery artifact, but its existence alone does not demonstrate that device restore has been tested or that a restore path is operational.

## Reproducibility

The checks above were performed against the supplied ZIP and its sole BIN member. The raw-image SHA-256 is recorded above so later analyses can confirm they are using the same bytes. No bytes were written to the radio.
