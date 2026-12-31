# AMIR BOOT HUB Flasher & Recovery

## Purpose

Provide independent host-side tools for installing and recovering AMIR BOOT HUB without relying on any receiver firmware.

Primary target: Windows 10/11 desktop application. Secondary target: browser companion for supported Chromium/Web Serial environments.

## Safety-first workflow

1. Detect the connected ESP32-S3 through the ROM serial downloader.
2. Read and display chip identity, MAC, flash manufacturer/device ID, and detected flash capacity.
3. Ask the user to confirm the ATS Mini V4 memory profile (OSPI or QSPI). Detection alone must not guess when ambiguous.
4. Read a full-flash image before any bootloader or partition-table write.
5. Validate image length, read-back consistency, and SHA-256; save a JSON manifest next to the raw image.
6. Parse the proposed bundle and show all image offsets, lengths, target regions, and erase-sector boundaries.
7. Reject overlaps, out-of-range writes, chip/profile mismatches, unsigned manifests, and unexpected offsets.
8. Require a deliberate confirmation before flashing.
9. Write only the declared regions and verify by read-back.
10. Save a diagnostic log and report exactly which regions were read, written, and verified.

## Windows application

### Recommended stack

- Python 3.11 x64 (the current Windows packaging workflow)
- CustomTkinter UI (implemented in `tools/boot-hub/radio_rescue_gui.py`)
- Pinned esptool dependency for ESP32 ROM serial protocol
- Project-owned bundle parser, manifest validator, hashing, and safety policy
- PyInstaller packaging for the portable Windows release

The UI must remain usable without internet for backup and recovery. Network access is only needed to check/download signed release bundles.

### Main screens

- Device: port selection, connect, chip identity, flash details, board profile
- Backup: full flash / selected regions, progress, hash verification, backup history
- Install: signed bundle selection, compatibility report, write map preview, confirmation
- Recovery: restore full image, restore bootloader + partition table, or restore selected regions
- Diagnostics: serial log, validation results, export report

### Command-line interface

Keep a CLI for support and advanced recovery. It must use the same validation layer as the GUI. Destructive commands require an explicit --confirm plus a matching typed device identifier; no implicit defaults.

## Browser companion

Use Web Serial in supported Chromium browsers. The browser tool must:

- Request serial access only after a user click.
- Display the selected port and chip identification.
- Parse the same signed bundle/manifest format as Windows.
- Show a precise write map before flashing.
- Support read-back and SHA-256 verification before it is considered a recovery-capable tool.
- Never claim full backup/restore support until tested across the target browsers and ATS Mini USB interface.

The browser companion is secondary. Windows remains the reference recovery tool.

## Backup file format

A backup consists of:

- flash.bin: raw bytes for the captured range
- manifest.json: schema version, board profile, chip family, MAC, flash ID/capacity, start offset, byte length, SHA-256, timestamp, tool version, and partition map if known
- diagnostics.txt: non-secret operation log

A full-chip backup is private device data. The application must warn users not to publish it. Do not collect or transmit backups automatically.

## Recovery modes

- Full restore: only when the backup exactly matches the target flash capacity and chip family.
- Boot recovery: restore the signed bootloader and partition table bundle to the documented offsets.
- Partition restore: restore only a named region after checking that its offset/size match the current validated partition map.

Never silently erase the whole flash. Never restore a backup from a different device without an explicit warning and a clear reason. Device-specific NVS/settings may not be portable.

## Required tests

- No device connected
- Unsupported chip
- Wrong flash capacity
- OSPI/QSPI profile mismatch
- Corrupted backup
- Truncated backup
- Wrong hash
- Invalid/unsigned manifest
- Overlapping write ranges
- Out-of-range offset
- Serial disconnect during read
- Serial disconnect during write
- Power loss during bootloader update
- Read-back mismatch
- Restore of matching full backup
- Restore attempt with a different flash size
- Verify that normal backup/recovery works offline

## Release policy

Do not publish the tool as recovery-capable until the full-flash read/write path and read-back verification pass on a physical ATS Mini V4. The first public version should be read-only backup + diagnostics. Bootloader writing is enabled only after a separately reviewed signed bundle format and recovery test.
