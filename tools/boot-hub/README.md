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

## Staged execution model

`staged_execution.py` models bounded staging and independent read-back SHA-256 verification. It deliberately refuses Direct execution. Its target protocol is a host-testable contract, not an ESP-IDF OTA adapter. The device bootloader's experimental Direct selector additionally requires an explicit Kconfig opt-in plus ESP-IDF RSA signed-app verification. In the current device layout, Direct from the authenticated project pool is the only project-execution prototype. OTA0 is reserved for BOOT HUB manager update/rollback and must not be shared with project images. The Python Staged module is a host-only behavioral model, not a device backend. A future staged implementation requires a separately allocated project execution partition and a reviewed boot-chain/recovery design. Direct remains disabled by default and is not deployment-approved; it requires exact partition, trust, return-to-manager and power-loss validation.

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
