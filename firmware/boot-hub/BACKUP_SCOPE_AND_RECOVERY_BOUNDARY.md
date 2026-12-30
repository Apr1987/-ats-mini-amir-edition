# Backup scope and recovery boundary

## Two different artifacts

The user supplied a raw full-flash-style image inside a ZIP archive. Its exact file length is 16 MiB, but the decoded ATS Mini partition table ends at 8 MiB and the upper 8 MiB is erased. This image is useful as a baseline for reverse engineering and offline recovery planning. It is not proof that the physical flash chip is 16 MiB; the backup utility may have padded a smaller read.

The BOOT HUB USB Serial/JTAG feature is a separate **project-image** backup/import protocol. It serializes one installed project image with a metadata envelope, validates the registry-bound SHA-256 on export, and on restore requires a matching currently trusted signed-catalog entry before routing bytes through the package verifier and transactional installer. It does not capture the full receiver flash.

## Exact scope of USB project backup

Included:
- One selected installed project's ESP application image.
- Project identity/version/board metadata and image digest in the AMIRBKP1 envelope.
- Bounded framed transfer with sequence numbers, CRC-32 and per-frame acknowledgement.
- Host-side envelope/length/digest validation.
- Device-side catalog authorization and transactional restore path.

Not included:
- Second-stage bootloader or bootloader configuration.
- Partition table.
- NVS, OTA selection metadata, settings partition.
- LittleFS filesystem, coredump partition or other device data.
- A complete image suitable for restoring the whole radio after partition-table or boot-chain changes.

## UI integration distinction

The USB endpoint is started independently in `app_main()`. The `ProjectManager` backup interface is still constructed with `UnavailableProjectBackup`, so the generic ProjectManager backup/restore UI path must not be described as connected merely because the USB endpoint exists. The USB host client is the explicit path for the separate project-image protocol.

## Deployment consequence

Before any partition migration or boot-chain write, a separately verified full-device recovery procedure is required. The supplied 16 MiB file is an offline reference, not a proven restorable image. The physical Flash JEDEC ID/capacity, read semantics of the original backup tool, and a sacrificial-device full restore test remain outstanding. No write to the user's radio is authorized or implied.
