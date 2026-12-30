# AMIR BOOT HUB: software-to-hardware readiness gate

This checklist is the hand-off boundary between repository work and the first controlled hardware session. A green host/CI build is not proof of safe flash layout, electrical compatibility, or recovery behavior.

## Current software state

| Area | State | Hardware/session dependency |
|---|---|---|
| UI, localization, encoder model and display integration | Implemented; host-tested | Panel ID, rotation, colors, encoder direction and button timing |
| OSPI/QSPI board profiles | Separate build profiles; OSPI is the owner's intended profile, not yet hardware-identified | Confirm PCB revision and Flash/PSRAM wiring; read-only probe reports Quad Flash and does not by itself identify the PSRAM bus topology |
| Flash identity telemetry | Owner-run read-only esptool probe confirms 16 MiB Flash (manufacturer 0x46, device 0x4018) | Reconcile Quad Flash with actual PCB bus wiring and selected software profile |
| Project-pool registry and extent allocator | Implemented; host-tested | Confirm candidate partition table and flash geometry |
| Package download and streaming verification | Implemented; fail-closed | Provision authenticated catalog trust root and signed release |
| Boot journal codec, redundant store and boot policy | Implemented; host-tested | Provision dedicated bootctl partition without disturbing receiver map |
| Direct project selector | Experimental compile path; disabled by default | Signed-app trust configuration and physical boot/recovery validation |
| Staged execution | Host-only behavioral model; not part of the current device layout because OTA0 is reserved for manager update/rollback | Requires a separately allocated project execution partition and a new boot-chain/recovery review before implementation |
| Project-level USB backup/restore | Firmware endpoint and host client are implemented for installed project images only. Export verifies stored bytes against the registry digest; restore requires exact trusted-catalog metadata and uses the transactional installer/read-back path. | Physical USB transfer, interruption and recovery remain untested; this is not a full-flash backup/restore tool |
| Wi-Fi credential persistence | Deliberately session-only | Decide whether persistent credentials are required and approve storage policy |
| Trial boot / health confirmation / rollback | Policy primitives exist; full project lifecycle is not closed | Requires project cooperation and controlled reset/power-loss tests |

## Non-negotiable safety gates

- Keep the receiver's current partition table unchanged until the exact board, Flash capacity, and recovery image are independently confirmed.
- The owner's read-only esptool probe measured 16 MiB Flash and 8 MiB PSRAM on the current unit. Keep the receiver's existing 8 MiB partition map unchanged until a separately reviewed migration and recovery plan is approved.
- Do not enable Direct execution merely because its compile-only profile passes. Its runtime signing gate must remain closed until the complete trust chain is provisioned and validated.
- Do not treat the host-only staged executor as a device OTA implementation. The device adapter, bootloader consumption path, exact-image verification, one-shot return-to-manager behavior, and interrupted-write recovery must all be complete before enabling it.
- The USB Serial/JTAG endpoint is a project-image transport, not a full-flash backup/restore facility. Do not describe it as a complete device recovery backup.
- The current ProjectManager backup interface is still wired to an unavailable implementation; the separate USB endpoint is started independently. Do not imply that the UI backup command is operational.
- Do not write to the user's primary radio during the first hardware session. Use a sacrificial board or a verified full recovery path.

## Information required from the owner

Provide these when available; private signing keys must remain private and must never be uploaded to the repository or sent in chat.

1. **Board identity:** ATS Mini V4 PCB revision and whether the physical board is OSPI or QSPI. If uncertain, a clear photo of both board sides and the Flash marking is sufficient for identification.
2. **Flash evidence:** read-only probe completed on 2026-12-29: ESP32-S3 reported Flash manufacturer 0x46, device 0x4018, 16 MiB capacity, Quad (4-line) Flash mode, and 8 MiB AP_3v3 PSRAM. See [READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md](READ_ONLY_HARDWARE_DISCOVERY_2026-12-29.md). The physical PCB bus topology still needs identification. The CI profiles intentionally retain the receiver's 8 MiB partition map and 8 MiB image-header flash-size setting; neither is a claim that the physical chip is only 8 MiB.
3. **Catalog trust:** the catalog public key/certificate (or its fingerprint and the local provisioning method). Keep its private signing key offline.
4. **Application signing:** confirm whether RSA signed-app images can be produced with a key you control. Only the public verification material is needed in the firmware configuration; never send the private key.
5. **Backup destination:** USB Serial/JTAG is the selected first transport. Firmware now exports an installed project read-only after verifying the complete flash image against the registry SHA-256; the host client validates the AMIRBKP1 envelope and project ID. Restore now requires exact signed-catalog matching and commits through the streaming package verifier, flash read-back and registry transaction. A same-version/same-digest release already installed is rejected without writes. The endpoint refuses to start if USB Serial/JTAG is configured as the console.
6. **Recovery arrangement:** confirm access to a USB data cable and a known working receiver firmware/recovery procedure before any write test.

## USB project-image transfer implementation status

- The host client uses 1024-byte frames, sequence numbers, CRC-32, bounded total size, exact envelope validation and SHA-256 preflight.
- Received backups are published atomically without overwriting an existing destination; partial transfers are removed.
- Restore preflight detects malformed/corrupt archives but is not authenticity verification. The device must re-authenticate against the currently trusted signed catalog and commit through the existing installer.
- Firmware uses a bounded background task, 1024-byte frames, sequence numbers, CRC-32, per-frame ACKs and streaming SHA-256 verification. Export performs no flash writes; restore writes only through the authenticated transactional project installer.
- Restore is accepted only when project ID, version, board variant, image size and digest exactly match the current signed catalog. The exact image is streamed through the package verifier and transactional installer; the device ACKs commit only after registry publication and read-back verification.
- Host CI covers the protocol and transfer state machine. No physical USB transfer or hardware timing test has passed.

## First hardware session: read-only first

1. Do not select an OSPI or QSPI hardware profile for a write test until the physical PCB revision and Flash/PSRAM bus wiring are identified. The read-only probe reports Quad Flash; see the hardware discovery record.
2. Verify LCD ID, orientation, backlight, encoder A/B direction and button.
3. Verify Wi-Fi scan/connect/disconnect without saving credentials.
4. Capture startup heap/stack telemetry and compare it with the CI size report.
5. Do not initialize, erase, or write bootctl, project_pool, OTA metadata, or the receiver partition table until the partition plan is explicitly approved and a recovery path has been demonstrated.

## Exit criteria before enabling project execution

- One selected backend (staged or direct) has a complete device implementation.
- Manager-to-project and project-to-manager hand-off are deterministic.
- A failed, corrupt, incompatible, or interrupted image always returns to the manager without selecting a different project.
- Boot journal transitions survive reset at every write boundary.
- Image authenticity and registry-bound exact-byte digest are both verified.
- Trial boot, health confirmation, fault counting and rollback are tested.
- Backup/restore is implemented or explicitly deferred from the first release.
- OSPI and QSPI builds, host tests, partition audit and physical recovery tests all pass on the exact candidate revision.
