# ATS Mini V4: read-only hardware discovery (2026-12-29)

This record captures owner-supplied output from read-only Espressif tools on the existing ATS Mini V4. No firmware, flash contents, partition table, or eFuse was written by these commands.

## Flash probe

Command: `python -m esptool --chip esp32s3 --port COM3 flash-id`

Observed:
- Chip: ESP32-S3 QFN56, revision v0.2
- Embedded PSRAM: 8 MiB, AP_3v3
- Crystal: 40 MHz
- USB mode: USB-Serial/JTAG
- Flash manufacturer ID: `0x46`
- Flash device ID: `0x4018`
- Detected flash capacity: 16 MiB
- Flash interface setting reported by eFuse: Quad (4 data lines)
- Flash voltage: 3.3 V

The 16 MiB capacity is now directly measured by the device probe. This supersedes the earlier uncertainty based only on the supplied 16 MiB dump, whose upper 8 MiB was erased and whose active partition map occupied 8 MiB.

## eFuse summary

Command: `espefuse --chip esp32s3 --port COM3 summary`

Security-relevant observations:
- `SECURE_BOOT_EN = False`
- `SPI_BOOT_CRYPT_CNT = 0b000` (flash encryption disabled)
- `SECURE_VERSION = 0`
- Secure Boot key revoke bits 0, 1 and 2 are clear.
- `DIS_DOWNLOAD_MODE = False`
- `DIS_FORCE_DOWNLOAD = False`
- `DIS_USB_SERIAL_JTAG = False`
- `DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE = False`
- `DIS_PAD_JTAG = False`
- `SOFT_DIS_JTAG = 0`
- PSRAM capacity fuse reports 8 MiB.
- Flash type fuse reports four data lines (Quad).

No MAC address, optional unique ID, calibration data, or raw key-block contents are reproduced here.

## Architecture implications

1. The 16 MiB physical Flash capacity and 8 MiB PSRAM capacity are confirmed for this unit.
2. The current receiver partition table remains an 8 MiB layout. A larger physical chip does not authorize changing that table or migrating partitions.
3. The observed Flash interface is Quad. Do not equate this with OSPI. The selected OSPI software profile must be reconciled with the actual board wiring and Flash/PSRAM bus topology before any hardware write or boot test.
4. Secure Boot and Flash Encryption are currently disabled. Direct project execution remains disabled by default. Do not burn eFuses as part of bring-up; irreversible security provisioning requires a separately reviewed key ceremony, recovery plan, and explicit owner authorization.
5. Download and USB Serial/JTAG paths are not fuse-disabled, which preserves diagnostic access as observed. This is not a guarantee against software configuration changes.
6. These probes are read-only and do not validate physical USB backup/restore, image boot, partition migration, power-loss behavior, or board-level OSPI/QSPI compatibility.

## Safety status

- No flash erase/write command was run.
- No eFuse burn command was run.
- No firmware was flashed.
- No partition migration was performed.
- Direct execution remains fail-closed and disabled.
