# AMIR BOOT HUB Interaction, Connectivity & Self-Update Specification

**Status:** Product and architecture specification. This document does not claim that the UI, Wi-Fi stack, keyboard, updater, or target firmware has been implemented or tested on hardware.

## Product commitments

AMIR BOOT HUB is a standalone management environment for ATS Mini. It is not a skin over a receiver firmware and must remain usable when no receiver project is installed or when a receiver project fails.

The manager UI has two supported languages from its first usable release:
- Persian (fa-IR), including right-to-left layout and correct Arabic-script glyph shaping.
- English (en), left-to-right layout.

The device must support local text entry, direct Wi-Fi setup, online project catalog access, and a separately managed BOOT HUB self-update path.

## 1. Localization and text rendering

### Language behavior
- First-boot language selection: فارسی / English.
- Language can be changed later from Settings without reinstalling.
- Persist the selected locale in manager-owned settings, not in a receiver project's settings.
- All user-facing strings use stable message keys; no UI labels are hard-coded into screen drawing code.
- Catalog metadata may provide localized names and descriptions, with English fallback when Persian text is absent.
- Numeric display follows a consistent policy. The UI may show Persian digits in Persian locale, while identifiers, hashes, IP addresses, firmware versions, and technical values remain in ASCII where that improves accuracy.

### Persian rendering requirements
- UTF-8 input and storage.
- Bidirectional text layout, including mixed Persian/English strings, numbers, punctuation, URLs, and project IDs.
- Arabic-script shaping and joining forms must be handled before glyph rasterization. A bidi algorithm alone is not sufficient for Persian shaping.
- Font assets must include Persian letters, Arabic glyph variants needed by Persian, punctuation, Latin letters, and digits.
- Truncation and scrolling must operate on shaped text boundaries, not arbitrary UTF-8 bytes.
- Layout direction is selected per screen/label, not globally forced for mixed technical content.

**Implementation note:** Before choosing the final rendering stack, verify the exact ESP-IDF, display driver, and graphics-library versions in the target project. If the selected UI library does not provide complete Arabic shaping, add a small shaping layer or a generated presentation-form mapping and test it with real Persian strings. Do not claim Persian support based only on the presence of Persian glyphs in a font.

## 2. On-device keyboard and text entry

A reusable virtual keyboard is available anywhere text is required.

### Input modes
- Persian letters.
- English lowercase and uppercase.
- Digits.
- Common symbols and punctuation.
- Password mode with masked characters and an explicit reveal action.
- A compact URL / technical-entry layout for network and diagnostic fields.

### Encoder interaction
- Rotate: move the selection.
- Short press: enter the selected character or activate the selected key.
- Long press: context action such as delete, clear, or switch keyboard page.
- Dedicated on-screen actions: space, backspace, clear, confirm, cancel, and language switch.
- Provide a visible text preview and cursor position. Editing must support insertion and deletion, not only append-at-end entry.

### Text handling
- Store strings as UTF-8 with explicit maximum lengths per field.
- Validate field-specific input before saving.
- Do not silently truncate passwords, SSIDs, URLs, or project identifiers.
- Avoid logging Wi-Fi passwords or other secrets.
- Keep the keyboard usable on the 320x170 display; use paged key groups rather than trying to show a desktop keyboard at once.

## 3. Wi-Fi manager

Wi-Fi is a manager-owned service, independent of receiver projects.

### Required screens and actions
1. Wi-Fi on/off.
2. Scan for nearby networks.
3. List SSID, signal strength, and security type when reported by the driver.
4. Select a network and enter its password using the on-device keyboard.
5. Connect, disconnect, forget a saved network, and retry.
6. Show connection state, assigned IP address, signal level, and last error in human-readable form.
7. Provide a manual reconnect action and a configurable reconnect policy.

### Security and credential handling
- Never display saved passwords in plain text by default.
- Keep credentials in manager-owned storage, separate from project data.
- Use encrypted NVS / flash encryption where supported and enabled by the final device security configuration. If encryption is not enabled, clearly document the at-rest protection limitation rather than implying credentials are hardware-protected.
- Do not send credentials to the project catalog, telemetry, or update service.
- Do not expose a password in diagnostic logs or crash reports.
- Support open networks and the authentication modes actually supported by the selected ESP-IDF build; report unsupported modes instead of pretending to connect.

### Network architecture
- A single network service owns Wi-Fi initialization, scanning, connection, and event handling.
- Catalog and update clients consume this service; they must not independently reconfigure the radio.
- Network loss must not crash or block the local UI. All network operations are asynchronous/state-driven with timeout and cancellation handling.
- The manager remains navigable offline. Installed projects and local recovery functions must not depend on internet access.

## 4. Online catalog and project operations

The catalog is read-only metadata until an explicit install/update action is confirmed.

Each catalog entry should include:
- Stable project ID and display name.
- Publisher / maintainer.
- Version and release channel.
- Supported board and hardware profile.
- Minimum manager protocol version.
- Image format and declared image size.
- SHA-256 digest.
- Cryptographic signature metadata.
- Release notes and optional localized descriptions.
- Download location and project compatibility constraints.

The manager must verify the manifest signature against a trusted key embedded in the manager before trusting catalog metadata. It must then verify the downloaded image digest and signature before any flash write. HTTPS is required for transport, but HTTPS alone does not replace signed artifacts.

Project installation continues to follow the existing transaction order: download, verify, compatibility check, write inactive/empty slot, read-back verify, then commit registry metadata. A failed operation must not replace the currently working project.

## 5. BOOT HUB self-update

The manager is a separate update target from receiver projects. Its update flow must not use the project installer as an unrestricted shortcut.

### User flow
1. Check for a newer stable release, with optional beta channel in advanced settings.
2. Display installed version, available version, release notes, image size, and compatibility.
3. Download to a staging area.
4. Verify signed release metadata, artifact signature, digest, hardware target, and manager/boot protocol compatibility.
5. Confirm that enough safe staging capacity exists.
6. Stage the update in a manager slot that is not currently executing.
7. Read back and verify the staged image.
8. Commit a one-time trial boot request.
9. Boot the new manager in probation mode.
10. Mark it healthy only after required startup checks pass; otherwise return to the previous known-good manager.

### Safety invariants
- Never erase the only known-good manager image during a normal self-update.
- Never commit the new manager as permanent before read-back verification and a successful trial boot.
- Power loss during download or staging must leave the currently running manager bootable.
- A failed trial boot must have a deterministic rollback path.
- Project slots, project registry, user settings, and saved Wi-Fi credentials must not be erased by a manager update.
- Bootloader and partition-table updates are a separate, higher-risk maintenance operation. They are not bundled into an ordinary BOOT HUB self-update.
- If the physical flash layout cannot provide a second manager slot safely, self-update must remain unavailable or use a separately validated recovery method. Do not overwrite the running manager in place.

### Important implementation dependency
A second-stage boot policy and a validated manager-slot layout are prerequisites for safe self-update. The current two-record boot-control host model is not yet a target bootloader, and current partition capacity has not been approved for migration. Do not assume that a data partition can be executed as an ESP application by the stock bootloader.

## 6. Recovery and offline operation

- Local recovery menu is always available without Wi-Fi.
- Provide diagnostics for manager image, boot metadata, project registry, and storage health.
- Offer USB/serial recovery through the documented ROM bootloader path where possible.
- A failed catalog connection, DNS failure, expired certificate, or unavailable server must not prevent local boot or recovery.
- Before any destructive recovery action, show the target, scope, and expected data loss and require explicit confirmation.

## 7. Suggested screen map

- Home: Boot project / Project catalog / Installed projects / Wi-Fi / Settings / Recovery.
- Project catalog: Featured / Search / Details / Install.
- Installed projects: Launch / Set preferred / Update / Remove / Diagnostics.
- Wi-Fi: Enable / Scan / Saved networks / Connection details.
- Settings: Language / Display / Input / Network / Update channel / About.
- BOOT HUB update: Check / Release details / Download and verify / Trial update status.
- Recovery: Health report / Backup / Restore / Safe reboot.

## 8. Acceptance tests

### Localization and keyboard
- Switch Persian and English, reboot, and verify locale persistence.
- Render Persian joining letters and mixed-direction strings such as a Persian sentence containing an ASCII project ID, version, IP address, and URL.
- Enter and edit Persian and English text with the encoder, including insertion in the middle, backspace, clear, cancel, and confirm.
- Verify password masking and ensure secrets do not appear in logs.

### Wi-Fi
- Scan and connect to a supported secured network.
- Handle wrong password, hidden SSID, weak signal, access-point loss, DNS failure, and reconnect.
- Verify the local UI and recovery menu remain responsive with Wi-Fi disabled or unavailable.
- Verify saved credentials remain separate from project settings and are not printed in logs.

### Self-update
- Reject unsigned, tampered, wrong-board, incompatible, and truncated artifacts.
- Simulate power loss at each update stage.
- Verify the current manager remains bootable until the trial image has passed health checks.
- Verify failed trial boot rolls back and preserves project registry and user settings.
- Verify no bootloader or partition-table write occurs during an ordinary manager update.

## 9. Delivery sequence

1. Freeze localization keys, locale storage format, and UI navigation model.
2. Inspect the actual display/input stack and implement text shaping proof-of-concept on host before target integration.
3. Implement keyboard model and host tests, then render it on the target display.
4. Implement Wi-Fi service behind a platform interface and test state transitions with a fake driver.
5. Integrate ESP-IDF Wi-Fi and credential storage after confirming the exact SDK and security configuration.
6. Define signed catalog/release manifest format and verification tests.
7. Complete second-stage boot policy, manager slot layout, and recovery provisioning.
8. Implement self-update only after the manager trial-boot and rollback path is validated.
9. Run hardware tests with full backup and recovery procedure documented before any flash-layout migration.

**Current boundary:** This specification records the intended behavior. It does not imply that these features are already implemented, that the current partition table supports them, or that any firmware has been flashed to the ATS Mini.
