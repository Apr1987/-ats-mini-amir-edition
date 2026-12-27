# AMIR BOOT HUB

## Goal

A small, standalone installer application for ATS Mini ESP32-S3 receivers. After its first USB installation, it connects to Wi-Fi, reads a curated firmware catalog, shows compatible projects on the receiver display, and installs the selected image without a computer.

This is an installer application, not a replacement for the ESP32 ROM or second-stage bootloader. The existing ESP32 bootloader and OTA partition table remain intact.

## Hardware target

- ESP32-S3 ATS Mini V4
- 320x170 display and rotary encoder
- OSPI and QSPI memory variants
- Separate LILYGO T-Embed SI4732 profile, hidden unless the detected board matches

The installer must use very little internal RAM, avoid initializing the SI4732 radio, and keep its catalog/download buffers bounded. PSRAM may be used for larger buffers when detected.

## User flow

1. On first boot, show AMIR BOOT HUB branding and a short setup prompt.
2. Scan for Wi-Fi networks; let the user select an SSID and enter its password using the on-device keyboard.
3. Fetch a small HTTPS catalog from the AMIR repository.
4. Sort compatible entries with **AMIR EDITION** pinned first and visually highlighted.
5. Show project name, maintainer, version, board compatibility, release date, short notes, and whether the image is verified.
6. Require a confirmation screen that names the exact board variant and warns that the selected firmware replaces the current application.
7. Download to the inactive OTA app slot, validate image metadata, board variant, OTA generation, declared size, and SHA-256 before selecting it for next boot.
8. Reboot into the new firmware. If the new image fails to boot, ESP32 rollback support should return to the previous valid app where the partition configuration and app rollback state permit it.

## Catalog policy

The device must never attempt to install every GitHub fork it discovers. A public repository is not proof that its binary is safe or compatible.

The catalog is curated and versioned. The catalog payload must be signed offline with Ed25519; the public verification key is embedded in the installer, while the private signing key is never stored in the repository or on the device. HTTPS protects transport, the signature authenticates the catalog, and the per-image SHA-256 digest detects a mismatched or corrupted binary. Each installable entry must provide:

- Stable project ID and human-readable project/maintainer names
- HTTPS release metadata URL and direct binary URL
- Explicit ATS Mini board variants: `ospi`, `qspi`, or `lilygo-t-embed`
- Minimum/maximum installer protocol and OTA-generation compatibility
- Exact image size and SHA-256 digest
- Release tag, notes URL, and publication timestamp
- A clear support status

Projects without a compatible OTA image and verifiable metadata may appear in an **information-only / USB required** section, but their Install action must be disabled. Unknown binaries, arbitrary URLs, redirects to non-HTTPS locations, and mismatched hashes are rejected.

The first catalog should recognize the upstream ATS Mini project, AMIR EDITION, and known community forks as catalog candidates. Candidate status does not imply that a compatible OTA binary exists. In particular, legacy projects without the ATSM OTA metadata must remain USB-only until they publish a compatible installer package.

## AMIR EDITION priority

AMIR EDITION is always the first featured entry, with a distinct badge and accent panel. It is not silently installed: the user still sees the version and confirms installation. A beta release must be labeled BETA and must not be presented as stable.

## Safety and recovery

- Never overwrite the bootloader, partition table, NVS, or LittleFS from the catalog installer.
- Only write to the inactive OTA application partition through the ESP32 Update/OTA API.
- Validate the board variant and OTA generation before writing any firmware bytes.
- Verify the full SHA-256 digest before marking the image bootable.
- Require explicit confirmation before every installation.
- Preserve the current app until the new image is validated and selected.
- If the target image is too large for the available OTA slot, reject it before writing.
- Keep a documented USB recovery route. A true bootloader/partition-table update remains a USB-only maintenance operation.

## Architecture

- `boot-hub/`: standalone Arduino sketch, independent of the receiver application.
- `boot-hub/catalog/`: catalog schema and curated project registry.
- `boot-hub/ui/`: small display screens and rotary navigation.
- `boot-hub/net/`: Wi-Fi setup, HTTPS catalog fetch, and bounded download.
- `boot-hub/installer/`: image validation, SHA-256 verification, OTA write, and reboot.
- CI builds OSPI and QSPI installer variants separately from the receiver firmware.

The first release should support the user's ATS Mini V4 OSPI board and the QSPI variant. LILYGO support is shown only when its hardware profile is selected at build time.

## Rollout plan

1. Freeze the protocol and catalog schema.
2. Build the minimal standalone installer shell and rotary UI.
3. Add Wi-Fi scan, password keyboard, and reconnect behavior.
4. Add catalog parsing and compatibility filtering.
5. Add SHA-256 verification and safe OTA installation.
6. Add CI builds, artifact checks, and recovery documentation.
7. Test on hardware with a known-good image, a deliberately wrong variant, a truncated download, a hash mismatch, and a failed-boot rollback.

No hardware installation should be attempted until the installer has passed the negative tests and its exact board profile has been confirmed.
