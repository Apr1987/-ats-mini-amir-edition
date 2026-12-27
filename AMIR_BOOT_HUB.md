# AMIR BOOT HUB

**Standalone boot and firmware management environment for ATS Mini V4**

## Product decision

AMIR BOOT HUB is an independent boot experience. It must start before any receiver firmware and must not require AMIR EDITION, upstream ATS Mini, or another developer's firmware to be installed or running.

The ESP32-S3 immutable mask-ROM downloader remains the silicon recovery layer. AMIR provides its own replaceable second-stage bootloader, its own boot policy, and a dedicated maintenance environment. The second-stage bootloader is not the ROM bootloader and cannot replace it.

## Important ESP32-S3 implementation boundary

The second-stage bootloader must remain small and conservative. Its job is to initialize the minimum hardware, validate boot metadata, select a valid image, and transfer control. ESP-IDF bootloader code cannot freely use ordinary application drivers/components, and the default partition-table location at 0x8000 severely limits bootloader size.

Therefore the complete 320x170 graphical interface, rotary navigation, Wi-Fi scanning, keyboard, HTTPS catalog, downloads, and firmware installation must not be forced into the second-stage binary.

The product will be delivered as one independent boot system with two tightly controlled pieces:

1. **AMIR second-stage bootloader:** a custom ESP-IDF bootloader at the standard bootloader flash offset. It owns startup policy, integrity checks, safe fallback, and launch of the dedicated BOOT HUB environment.
2. **AMIR BOOT HUB maintenance environment:** a dedicated, protected factory/maintenance image in its own partition. It is not the receiver application and does not depend on receiver firmware. It owns the display UI, Wi-Fi, signed catalog, downloads, backup/restore orchestration, and selection of receiver firmware.

The maintenance environment is technically an ESP32 application-format image because that is the supported execution model for code with full drivers and networking. Product-wise it is the standalone boot/maintenance environment, not a feature or app running inside a radio firmware. The receiver firmware remains a separate payload that BOOT HUB launches only after selection.

## Hardware target

- ATS Mini V4, ESP32-S3-WROOM-1 MCN16R8
- 16 MB physical flash, 8 MB Octal PSRAM on the user's board
- 320x170 display and rotary encoder
- OSPI and QSPI profiles must be built and identified separately
- LILYGO T-Embed is a separate board target and must never be offered an ATS Mini image

The current receiver partition table uses a 0x8000 partition-table offset, two 0x300000 OTA slots, LittleFS, NVS/settings, and coredump. It has no dedicated factory BOOT HUB partition. A new partition map is therefore a coordinated migration, not a drop-in bootloader replacement. Exact offsets and sizes must be calculated against the 8 MB firmware build configuration and 16 MB physical flash, then validated against the actual module and flash ID before any write.

Do not change the existing receiver partition table until the new map, migration path, and recovery package have passed automated checks and a full flash backup has been captured.

## Boot flow

1. ESP32-S3 ROM starts and provides the immutable serial download/recovery path.
2. AMIR second-stage bootloader validates its metadata and finds the dedicated BOOT HUB maintenance image.
3. BOOT HUB starts as the first user-visible environment after power-on.
4. BOOT HUB identifies the board profile and checks boot state.
5. The user can connect to Wi-Fi, view the signed firmware catalog, inspect project/version/variant/status, and install a compatible image.
6. AMIR EDITION is always pinned first and visually featured. Beta builds are clearly labeled.
7. The user can also select a previously installed receiver firmware, enter recovery, or open backup/restore functions.
8. The bootloader and maintenance environment remain available independently of whichever receiver firmware is installed.

## Firmware catalog security

The catalog is curated and versioned. Its canonical payload must be signed offline with Ed25519. The public verification key is embedded in BOOT HUB; the private signing key must never be stored in the repository, on the receiver, or in build logs.

HTTPS protects transport. The Ed25519 signature authenticates the catalog. A SHA-256 digest validates each downloaded image. Each installable entry must include:

- Stable project ID, project name, maintainer, and description
- HTTPS repository/release/notes URLs
- Explicit board variants: ospi, qspi, or lilygo-t-embed
- Exact asset size and SHA-256 digest
- Release tag/version and publication timestamp
- Minimum/maximum BOOT HUB protocol compatibility
- Firmware image format and partition target
- Support status and channel

Unknown URLs, non-HTTPS redirects, unsupported image formats, mismatched variants, invalid signatures, incorrect sizes, and hash mismatches must be rejected before writing.

AMIR EDITION remains the featured priority entry. A project may appear as information-only or USB-only if no verified compatible image exists. No project is considered installable merely because its repository is public.

## Installation and rollback policy

- Receiver firmware updates write only to the inactive receiver slot.
- Never overwrite the active receiver image while downloading or validating a replacement.
- Verify catalog signature, board variant, image metadata, declared size, and SHA-256 before marking an image bootable.
- Keep a known-good receiver image whenever partition capacity permits.
- Require explicit confirmation showing project, version, board variant, and target slot.
- A failed first boot must return to the last known-good receiver image.
- Bootloader/partition-table updates are a separate maintenance operation and are never delivered as ordinary catalog firmware updates.
- Bootloader updates require a signed bundle, exact hardware match, full pre-update backup, power/battery checks, and a tested recovery route.

## Windows Flasher and Recovery tool

A standalone Windows desktop tool will be provided for first installation, maintenance, and recovery. It must not depend on the receiver firmware.

Required capabilities:

- Detect ESP32-S3 and serial port; show chip, flash ID/size, MAC, and detected bootloader state.
- Require explicit board/profile confirmation (OSPI or QSPI); never infer a memory variant from an ambiguous signal.
- Read the complete physical flash before first installation and save a timestamped backup.
- Verify backup length and SHA-256, then reopen and verify the saved file before permitting writes.
- Create a manifest containing chip identity, flash size, detected offsets, tool version, timestamp, and hashes.
- Offer safe installation of the signed boot bundle, partition table, and maintenance image with a preview of every address range.
- Provide recovery modes: restore full flash, restore bootloader/partition table, or restore selected data partitions.
- Validate file sizes, address ranges, overlap, chip family, and image signatures before flashing.
- Verify written regions by read-back where supported.
- Produce a plain-text diagnostic log with no Wi-Fi passwords or signing secrets.
- Never erase the full chip by default. Full erase must be a separate, clearly warned advanced operation.

Implementation direction: Python desktop application with a small UI, using a pinned esptool version and a project-owned manifest/validation layer. Package as a signed Windows executable when release infrastructure is ready. Keep command-line mode available for advanced recovery.

## Browser Flasher

A browser-based companion may be provided for supported Chromium browsers using Web Serial and an ESP32 serial flashing implementation. It must run locally in the browser, show the selected port and exact write ranges, and require a verified backup before bootloader writes.

Browser limitations must be explicit: Web Serial support varies by browser/OS, USB permissions require user interaction, and browser-based full-flash backup/restore must be tested before it is advertised as supported. The Windows tool remains the primary recovery path.

## Backup format

A backup is an immutable raw flash image plus a JSON manifest. The manifest includes:

- Board profile and chip identity
- Flash capacity and flash ID
- Image byte length
- SHA-256 digest
- Capture timestamp and tool version
- Partition map and offsets, when safely detected
- Backup scope: full flash or selected regions

Never edit the original backup in place. Restores must verify the manifest and image digest first. A full-flash backup can contain device-specific data; warn users to keep it private.

## Repository layout

- boot-hub/bootloader/: ESP-IDF second-stage bootloader project and configuration
- boot-hub/runtime/: dedicated BOOT HUB maintenance environment
- boot-hub/partitions/: versioned partition maps and migration metadata
- boot-hub/catalog/: catalog schema, curated registry, signing/verification tooling
- tools/windows-flasher/: desktop Flasher and Recovery application
- tools/web-flasher/: browser companion
- tools/backup-format/: manifest schema and validation utilities
- .github/workflows/boot-hub.yml: independent CI for bootloader, runtime, host tools, and release bundles

The BOOT HUB pipeline must remain independent from the AMIR EDITION receiver-firmware pipeline.

## Delivery phases

1. Freeze hardware facts, partition-map proposal, boot policy, and recovery requirements.
2. Build the Windows read-only detector and full-flash backup/verification path first.
3. Build a recovery-only serial flashing path and test it against a known-good stock layout.
4. Build the minimal ESP-IDF second-stage bootloader and prove it can launch the existing receiver firmware.
5. Add the dedicated BOOT HUB maintenance image and display/rotary UI.
6. Add signed catalog verification and read-only project listing.
7. Add inactive-slot installation, validation, and rollback.
8. Add browser companion after Windows recovery is reliable.
9. Run destructive fault-injection tests on a spare/test unit before touching the user's daily receiver.

## Non-negotiable release gates

- No bootloader or partition-table release without a full-flash backup and tested ROM-download recovery.
- No flashing based only on a filename or catalog label.
- No unverified binary or unverified hardware profile.
- No automatic full-chip erase.
- No claim of hardware compatibility before physical ATS Mini V4 testing.
- Every release bundle includes hashes, a signed manifest, exact flash offsets, recovery instructions, and a matching host-tool version.
