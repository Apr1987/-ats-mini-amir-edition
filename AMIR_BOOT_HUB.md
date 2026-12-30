# AMIR BOOT HUB

**Standalone boot and firmware management environment for ATS Mini V4**

## Product decision

AMIR BOOT HUB is an independent boot experience. It must start before any receiver firmware and must not require AMIR EDITION, upstream ATS Mini, or another developer's firmware to be installed or running.

The ESP32-S3 immutable mask-ROM downloader remains the silicon recovery layer. AMIR provides its own replaceable second-stage bootloader, its own boot policy, and a dedicated maintenance environment. The second-stage bootloader is not the ROM bootloader and cannot replace it.

## Important ESP32-S3 implementation boundary

The second-stage bootloader must remain small and conservative. Its job is to initialize the minimum hardware, validate boot metadata, select a valid image, and transfer control. ESP-IDF bootloader code cannot freely use ordinary application drivers/components, and the default partition-table location at 0x8000 severely limits bootloader size.

Therefore the complete 320x170 graphical interface, rotary navigation, Wi-Fi scanning, keyboard, HTTPS catalog, downloads, and firmware installation must not be forced into the second-stage binary.

The product is an independently designed standalone multi-project boot and firmware platform, branded as AMIR BOOT HUB. It is not an ordinary feature inside a receiver firmware and is not constrained to a two-slot A/B model.

It consists of two coordinated pieces:

1. **AMIR second-stage bootloader:** a small custom ESP-IDF bootloader at the standard bootloader flash offset. It performs minimum hardware initialization, validates boot state, and starts the dedicated manager image. It stays deliberately small.
2. **AMIR BOOT HUB manager:** a dedicated protected image in its own flash partition. It starts before any receiver firmware, owns the screen and rotary UI, Wi-Fi, signed catalog, download/install workflow, multi-project selection, backup/restore functions, and recovery menu. It is independent of the installed receiver firmware.

The manager image uses the ESP32 application image format so it can use the display, Wi-Fi, storage, and other full runtime drivers. This is an implementation detail, not a dependency on another radio app. The user experience and product role are those of a standalone boot manager, matching the operating model of Diamond Dual Boot.

## Hardware target

- ATS Mini V4, ESP32-S3-WROOM-1 MCN16R8
- 16 MB physical flash, 8 MB Octal PSRAM on the user's board
- 320x170 display and rotary encoder
- OSPI and QSPI profiles must be built and identified separately
- LILYGO T-Embed is a separate board target and must never be offered an ATS Mini image

The current receiver partition table uses a 0x8000 partition-table offset, two 0x300000 OTA slots, LittleFS, NVS/settings, and coredump. It has no dedicated factory BOOT HUB partition. A new partition map is therefore a coordinated migration, not a drop-in bootloader replacement. Exact offsets and sizes must be calculated against the 8 MB firmware build configuration and 16 MB physical flash, then validated against the actual module and flash ID before any write.

Do not change the existing receiver partition table until the new map, migration path, and recovery package have passed automated checks and a full flash backup has been captured.

## Boot flow and on-device experience

1. ESP32-S3 ROM starts and retains its immutable USB serial recovery path.
2. AMIR second-stage bootloader validates boot metadata and launches the protected AMIR BOOT HUB manager partition.
3. The AMIR BOOT HUB screen appears before any receiver firmware.
4. The home menu presents an installed-project library, Wi-Fi / Online Catalog, Storage Manager, Backup & Restore, Settings, and Recovery.
5. The installed-project library discovers all configured application slots and displays each project's name, version, board variant, storage capacity, and Ready/Empty/Invalid status. The number of installed projects is capacity-driven, not fixed at two.
6. The rotary encoder moves through the menu; a short press selects and a long press opens contextual actions. Exact gestures will be configurable.
7. A configurable auto-start countdown launches the last-used or user-preferred valid project. The countdown can be cancelled by moving the encoder or pressing a key.
8. If the selected slot fails validation or does not complete its first-boot health check, the manager returns to its own recovery screen and offers another healthy installed project.
9. The online catalog is opened from the manager itself. AMIR EDITION is always pinned first, visually featured, and clearly marked Beta when applicable.
10. The manager, its settings, and recovery functions remain available regardless of which receiver firmware is installed.

## Core feature parity target

The first target is a standalone multi-project platform, implemented independently:

- More than two independently installed receiver projects, limited by verified flash capacity and the configured application-slot pool.
- Independent install, update, launch, backup, restore, and uninstall operations for each project.
- Best-fit allocation across predefined application-slot size classes; no claim of arbitrary runtime partition resizing.
- Boot menu on every power-up, configurable auto-start countdown, remembered default project.
- Wi-Fi configuration and connection status on the radio screen.
- Online catalog with AMIR EDITION featured first, plus compatible third-party projects.
- Transaction-safe installation: download and verify first, then write only the selected empty or update slot while preserving a known-good copy whenever capacity permits.
- Full-flash backup and restore, plus manager settings backup where feasible.
- Recovery checks for invalid partition maps, missing images, failed updates, and interrupted installs.
- Firmware metadata, release notes, hashes, and board compatibility shown before installation.
- Separate OSPI and QSPI packages. Never cross-install between profiles.
- No dependency on another firmware's OTA implementation or web server.


## Firmware catalog security

The catalog is curated and versioned. The implemented catalog verifier and host signing tool use RSA-3072 with SHA-256 and PKCS#1 v1.5 signatures over the exact catalog JSON bytes. The public verification key is embedded in BOOT HUB only after its fingerprint is reviewed and approved; the private signing key must remain offline and must never be stored in the repository, on the receiver, or in build logs.

HTTPS protects transport. The RSA-3072 signature authenticates the catalog. A SHA-256 digest validates each downloaded image. This catalog trust key is separate from the ESP32 Secure Boot v2 signed-application key. Each installable entry must include:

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

- The manager and its own partition are protected from ordinary receiver firmware installs and OTA updates.
- The partition table defines a pool of application slots with deliberate size classes. The manager assigns projects to compatible empty slots using best-fit allocation.
- The first implementation is dynamically managed but physically partitioned: slots are predefined by the partition table and are not resized at runtime.
- Downloads are staged and verified before flash writes. Catalog signature, board variant, image metadata, declared size, and SHA-256 are mandatory.
- Install/update/uninstall actions identify the exact project and target partition and require confirmation.
- Preserve a known-good project during updates whenever capacity permits. If no spare compatible slot exists, clearly disclose that safe side-by-side update is unavailable.
- A failed first boot returns to the manager, which can select another healthy installed project or recovery.
- Bootloader and partition-table updates are separate maintenance operations, never ordinary catalog firmware updates.
- Manager/bootloader updates require a signed bundle, exact hardware match, verified full-flash backup, power checks, and tested ROM-download recovery.
- Partition capacity and all offsets must be validated against the actual 8 MB/16 MB flash configuration before selecting final slot sizes.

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
- boot-hub/MULTI_PROJECT_STORAGE.md: multi-project storage, allocation, and boot-policy architecture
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
