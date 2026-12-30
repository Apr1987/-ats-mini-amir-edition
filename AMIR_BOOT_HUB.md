# AMIR BOOT HUB

**Standalone multi-project firmware manager and recovery environment for ATS Mini V4**

## Product contract

AMIR BOOT HUB is a separate ESP-IDF application that owns project discovery, catalogue policy, installation, verification, launch requests, backup/restore coordination and recovery UI. It is not a feature inside AMIR EDITION and must remain usable independently of the currently installed receiver project.

The implementation uses a deliberately conservative hybrid architecture:

- A stable Factory application hosts BOOT HUB.
- A single supported OTA execution partition is used for staged project launch.
- Independently stored project images live in a bounded data pool and are copied to the execution partition only after verification.
- Direct execution from a dedicated application extent is an optional backend, disabled unless the exact board, trust, selector, rollback and recovery gates are satisfied.
- The storage model and project identity are independent of the selected execution backend.

Do not describe the current design as an already deployed custom second-stage bootloader, arbitrary runtime partition resizing, or a production multi-app-slot partition table. Those are not current device capabilities.

## Hardware and flash baseline

- Target: ATS Mini V4, ESP32-S3-WROOM-1 MCN16R8.
- Physical flash: 16 MiB, confirmed by a read-only owner-run JEDEC/esptool probe.
- PSRAM: 8 MiB AP_3v3.
- Flash eFuse mode: Quad. The OSPI profile describes the F4R8 memory configuration and Octal PSRAM; it does not mean Octal Flash.
- Display: 320x170 with rotary encoder.
- OSPI and QSPI firmware profiles must remain distinct. LILYGO T-Embed is a separate target and must never receive an ATS Mini image.

The active receiver partition table remains the existing 8 MiB layout in `ats-mini/partitions.csv`. The upper physical flash half being erased in the captured image is not spare storage approval. LittleFS and settings are actively owned by the receiver and must not be silently repurposed.

No partition migration, production flash write, eFuse write, or hardware installation is authorized by this design document.

## Runtime architecture

The BOOT HUB application is a native ESP-IDF 5.5.6 project. It reuses the ATS Mini display implementation where practical and has host-testable UI and policy layers.

The intended runtime flow is:

1. Boot the stable manager image through the supported ESP-IDF boot chain.
2. Initialize the display and rotary input; keep a serial diagnostic fallback.
3. Reconcile durable boot-control state when a separately provisioned boot-control region is present.
4. Discover installed project records and verify their compatibility/readiness.
5. Present installed projects, catalogue, storage, backup/restore, diagnostics and recovery.
6. For staged execution, authenticate and verify the stored project image, copy it to the supported OTA execution partition, independently verify the destination bytes, and only then request a one-shot launch.
7. Require a project-scoped healthy-start acknowledgement before marking a launch successful.
8. On a failed or interrupted launch, return to the stable manager/recovery path without silently launching a different project.

The Direct execution selector is a prototype and remains disabled by default. Its Kconfig gates, signed-app trust configuration and hardware recovery proof are release blockers, not user-facing capabilities.

## Catalogue and package security

The implemented catalogue trust path uses RSA-3072 with SHA-256 and PKCS#1 v1.5 signatures over the exact catalogue JSON bytes. Do not substitute Ed25519 or another algorithm without a coordinated code, schema, key-provisioning and test migration.

- The catalogue public key is provisioned only after its fingerprint has been independently reviewed.
- The private signing key remains offline and outside the repository, receiver and CI logs.
- HTTPS protects transport; the catalogue signature authenticates catalogue metadata.
- Each package is checked against its authenticated project identity, board variant, exact byte length and SHA-256 digest.
- ESP application-image signature validation is a separate trust layer and must not be confused with catalogue authentication.
- Unknown URLs, insecure redirects, unsupported formats, variant mismatches, invalid signatures, size mismatches and digest mismatches fail closed before writes.

The catalogue and package pipeline is not considered production-ready until the release key is provisioned through a reviewed process and end-to-end negative tests prove rejection of tampered metadata and payloads.

## Installation, launch and rollback

- Keep the receiver partition table unchanged until the candidate layout, migration, backup, restore and recovery path are validated.
- Keep the manager's stable Factory image separate from project execution.
- Staged execution must verify both the stored source image and the final OTA destination image.
- A launch request must be bound to the exact project ID, version, board variant, image size and digest.
- Preserve the manager and a known-good recovery path during every update.
- A project is not healthy merely because the image was copied or launched. It must complete the project-scoped startup handshake.
- Interrupted writes, reset during copy, malformed records, invalid signatures, wrong board variants and corrupted destination bytes must all fail closed.
- Do not claim arbitrary runtime partition resizing. The physical storage map is fixed by the selected partition table.

## AMIR RADIO RESCUE for Windows

The companion utility under `tools/boot-hub` provides:

- Read-only ESP32-S3 / flash identification.
- Full 16 MiB raw flash backup.
- A JSON manifest containing device identity, exact image length and SHA-256.
- Offline backup verification, including image size and digest.
- Full-image restore only after explicit confirmation and matching flash capacity and device MAC.

The full-flash restore path is destructive and must never be the default action. The backup must be verified before restore, and a mismatched device must be rejected before any write.

The current Windows tool is not yet hardware-validated as a recovery product. Its host tests do not prove USB reliability, complete read-back, power-loss behavior or successful physical restore. BOOT HUB installation remains blocked until a production partition map and a signed, recovery-capable release bundle are approved.

A project-image backup is not a full-flash backup. It does not replace the complete 16 MiB image and manifest required for boot-chain recovery.

## Resource and compatibility policy

- Keep ESP-IDF pinned to the version used by CI.
- Build and inspect OSPI and QSPI separately.
- Keep LILYGO T-Embed as a separate build target and package identity.
- Track app, bootloader, IRAM, DRAM, PSRAM, stack-usage and partition headroom.
- Do not add a second display driver or duplicate existing receiver functionality without a measured incompatibility or missing capability.
- Bound buffers and file sizes; stream large transfers rather than allocating unbounded RAM.
- Keep cryptographic operations and flash writes out of latency-sensitive UI/input loops.

## Release gates

A software release may be called build-validated only when the exact head passes:

1. Python compile and complete host unit tests.
2. Catalogue schema and signature/tamper tests.
3. Current and experimental partition audits, with experimental tables clearly labelled.
4. Host UI/model tests and standalone ATS Mini tests.
5. ESP-IDF 5.5.6 OSPI and QSPI builds, including the isolated rollback candidate where configured.
6. Artifact inspection for image sizes, partition geometry, bootloader hooks, memory maps and stack usage.
7. Receiver firmware OSPI, QSPI and LILYGO build matrix when shared receiver sources are changed.

Hardware acceptance is separate and requires a sacrificial/test unit, verified full-flash backup, read-back checks, controlled power-loss tests, USB recovery proof, display/encoder/Wi-Fi validation and successful restore. CI success alone never authorizes flashing.

## Repository map

- `firmware/boot-hub/`: native ESP-IDF manager and host-testable policy/runtime components.
- `firmware/boot-hub/partition-candidates/`: experimental layouts only.
- `tools/boot-hub/`: Windows RADIO RESCUE, USB backup client, catalogue validation and host utilities.
- `ats-mini/partitions.csv`: current receiver partition table; do not modify without an approved migration.
- `.github/workflows/boot-hub-ci.yml`: independent BOOT HUB validation pipeline.

## Non-negotiable safety rules

- No unverified binary or ambiguous board profile may be written.
- No automatic full-chip erase.
- No partition-table migration without a verified full-flash backup and tested recovery.
- No direct execution unless all production trust and recovery gates are enabled and proven.
- No claim of physical hardware compatibility before physical validation.
- Never store private signing keys, Wi-Fi credentials or device-specific full-flash backups in the repository.
