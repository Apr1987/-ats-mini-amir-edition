# AMIR BOOT HUB and RADIO RESCUE host tools

## Current scope and product boundary

This document describes the host-side tools currently present under `tools/boot-hub/`. It is not a claim that a complete general-purpose BOOT HUB flasher or browser recovery application has shipped.

The current Windows RADIO RESCUE application provides:
- Read-only ESP32-S3 and flash identification.
- Full 16 MiB raw-flash backup through the ROM serial downloader.
- A JSON manifest bound to device identity, image length and SHA-256.
- Offline backup verification and partition-table inspection from a saved image.
- Full-image restore only after explicit confirmation, exact flash-capacity match, valid manifest/hash and matching ESP32-S3 MAC.

The separate AMIR BOOT HUB Backup GUI is a project-image backup utility. A project-image backup is not a full-chip backup and is not a substitute for RADIO RESCUE's complete 16 MiB image and manifest.

## Implemented Windows stack

- Windows 10/11 x64.
- Python 3.11 x64 in the current packaging workflow.
- CustomTkinter UI in `tools/boot-hub/radio_rescue_gui.py`.
- Pinned esptool dependency for ESP32 ROM serial communication.
- PyInstaller portable packaging.
- The exact dependency pins are maintained in `tools/boot-hub/requirements-rescue.txt` and the relevant workflow.

The portable package and smoke-test workflow has passed on the recorded tool-source baseline (RADIO RESCUE run `52847830238`). This is host/CI evidence only.

## RADIO RESCUE safety model

1. Identify the target ESP32-S3 and query physical flash capacity.
2. Refuse a full backup unless the detected capacity is exactly 16 MiB.
3. Read the full image and reject a short read.
4. Publish the image and manifest atomically; record SHA-256 and device MAC.
5. Verify manifest schema, image size, filename binding, MAC format, timestamp, metadata bounds and SHA-256 before restore.
6. Require explicit restore confirmation.
7. Recheck exact flash capacity and matching MAC before issuing the full-image write.

A full-flash restore is destructive. Never use it as a routine update operation or on a device that does not match the backup manifest.

## Known implementation limits

- Backup currently performs one full device read. It does not perform a second independent device read to compare two captures for consistency.
- The Python full-restore path does not perform a separate post-write full 16 MiB read-back verification.
- Existing host tests cover short reads, USB disconnect, modified/corrupt backup rejection, restore confirmation, capacity mismatch, MAC mismatch, partition-table validation, timeout and fail-closed install behavior. These tests do not prove physical USB reliability, power-loss behavior or successful physical restore.
- No physical ATS Mini V4 recovery acceptance is claimed.
- No eFuse operation is implemented.
- The browser companion and the general-purpose signed bundle flasher described in older design notes are not part of the currently validated RADIO RESCUE Windows product.

## Release and recovery gates

Before calling RADIO RESCUE a hardware-proven recovery product:
- Validate a complete 16 MiB read on a sacrificial/test ATS Mini V4.
- Establish independent read-consistency evidence.
- Test USB interruption and power-loss behavior.
- Add/perform a separately reviewed post-write verification strategy.
- Perform a controlled restore on a device-matched test unit and verify boot/recovery behavior.
- Preserve the original verified backup and diagnostic evidence.

Before enabling BOOT HUB installation or bootloader/partition writes:
- Approve a production partition map and signed release bundle format.
- Verify exact board profile and write map.
- Prove backup, read-back, interruption recovery and return-to-manager behavior.
- Keep the active receiver partition table unchanged until a separately approved migration and recovery plan is validated.

CI success never authorizes flashing. Do not store private signing keys, Wi-Fi credentials or device-specific full-flash backups in the repository.
