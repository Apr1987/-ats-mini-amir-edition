# AMIR BOOT HUB host-side tools

These tools are development and release-engineering utilities. They do not authorize flashing a device or override the firmware's fail-closed trust and execution gates.

## Catalog release signing

The firmware verifies a detached ASN.1/DER signature over the exact catalog bytes using RSA-3072-or-stronger with SHA-256. The device verifier rejects ECDSA and undersized RSA keys. Use an offline release-signing workstation:

```powershell
python tools/boot-hub/sign_catalog.py keygen --private-key .\release-private.pem --public-key .\catalog-public.pem
python tools/boot-hub/sign_catalog.py sign --private-key .\release-private.pem --catalog .\catalog.json --signature .\catalog.json.sig
python tools/boot-hub/sign_catalog.py verify --public-key .\catalog-public.pem --catalog .\catalog.json --signature .\catalog.json.sig
```

The key-generation command creates an encrypted RSA-3072 private key by default. Keep the private key offline and backed up securely. Only the public PEM belongs in `CONFIG_AMIR_BOOT_HUB_CATALOG_PUBLIC_KEY_PEM`; never commit the private key. The URL and public key must be provisioned through a reviewed release process. The script refuses to overwrite key or signature files. Key rotation and catalog freshness/anti-rollback policy still require release governance.

## Backup archive model

`backup_restore.py` provides a host-only bounded archive envelope. Export validates the verifier-issued package identity and exact image bytes. Restore rejects duplicate or unexpected metadata keys, malformed identity fields, truncated or oversized payloads, and digest mismatches before invoking the trusted verifier. The verifier must authenticate the exact identity and image; only then does the repository transaction coordinator install the image. Repository commit failures retain the previous installed image and release the staged allocation, as covered by transaction tests. This host archive model is separate from the firmware USB Serial/JTAG project-image transport described below. It does not provide full-device backup or removable-media I/O.

## USB serial backup transport contract

`usb_backup_protocol.py` implements bounded version-1 framing, sequence
numbers, exact-length reads, and CRC-32 validation. `usb_backup_client.py`
provides host-side backup download and restore upload over pyserial. Install
the optional host dependency with `python -m pip install pyserial`.

The firmware-side USB Serial/JTAG endpoint is implemented in
`firmware/boot-hub/main/usb_backup_service.cpp`. It provides bounded project-image
export with registry-digest readback and signed-catalog-bound restore through
the existing streaming verifier and transactional installer. The host client
and firmware now implement the same version-1 frame contract. See
[`USB_BACKUP_PROTOCOL.md`](../../firmware/boot-hub/USB_BACKUP_PROTOCOL.md).

Important limits: this is **project-image** backup/restore, not full-flash
recovery. The generic on-device ProjectManager Backup/Restore UI still uses an
explicit unavailable adapter; transfers are initiated by the host client.
USB Serial/JTAG transport, disconnect recovery, and power-interruption behavior
have not yet been validated on physical hardware. Host protocol tests do not
replace that integration test.

## Project execution model

The accepted hybrid architecture in `firmware/boot-hub/ADR-0002-hybrid-project-execution.md` is storage-neutral and supports separate execution backends:

- **Staged execution** is the first implementation target. A verified stored image is copied into the one supported OTA execution partition, the destination is independently verified, and only then is a one-shot launch requested.
- **Direct execution** is an optional optimization for a dedicated application extent with a deterministic project-aware bootloader selector. It remains disabled by default and is not deployment-approved.
- **External staged execution** is a future provider and does not imply external storage is currently supported on ATS Mini.

`staged_execution.py` is a host-only behavioral model for bounded staging and independent read-back SHA-256 verification. It is not an ESP-IDF OTA adapter and must not be represented as device functionality. The experimental Direct selector also requires explicit Kconfig opt-in, ESP-IDF RSA signed-app verification, exact project identity binding, a valid boot-control journal and a verified project pool. Both backends require exact partition geometry, project health acknowledgement, return-to-manager behavior, rollback policy and power-loss recovery tests before production use. Never share physical extents or recovery assumptions between the stored-image pool and a dedicated app partition.

## Partition audit

`partition_audit.py` is a read-only CSV validator. It checks flash bounds, overlap, labels, and alignment.

```powershell
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16 --json
```

## Tests

```powershell
python -m unittest discover -s tools/boot-hub/tests -v
```

Host tests establish software contracts only. They do not prove flash geometry, secure-boot efuse state, power-loss behavior, bootloader handoff, or hardware compatibility.

## Windows USB project backup interface

Launch `tools/boot-hub/AMIR_BOOT_HUB_BACKUP.bat` on Windows (Python 3.11+, Tkinter and pyserial required; install pyserial with `python -m pip install pyserial`). The GUI lists serial ports, downloads a validated project-image backup, and preflights a selected backup before requesting signed-catalog-bound restore. It reuses `usb_backup_client.py` and the existing version-1 protocol. This is project-image backup/restore only, not full-flash recovery. Physical USB transport and interruption recovery remain unvalidated on hardware.
