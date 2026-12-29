# AMIR BOOT HUB host-side tools

These tools are development and release-engineering utilities. They do not authorize flashing a device or override the firmware's fail-closed trust and execution gates.

## Catalog release signing

The firmware verifies a detached ASN.1/DER signature over the exact catalog bytes using RSA or ECDSA with SHA-256. Use an offline release-signing workstation:

```powershell
python tools/boot-hub/sign_catalog.py keygen --private-key .\release-private.pem --public-key .\catalog-public.pem
python tools/boot-hub/sign_catalog.py sign --private-key .\release-private.pem --catalog .\catalog.json --signature .\catalog.json.sig
python tools/boot-hub/sign_catalog.py verify --public-key .\catalog-public.pem --catalog .\catalog.json --signature .\catalog.json.sig
```

The key-generation command creates an encrypted RSA-3072 private key by default. Keep the private key offline and backed up securely. Only the public PEM belongs in `CONFIG_AMIR_BOOT_HUB_CATALOG_PUBLIC_KEY_PEM`; never commit the private key. The URL and public key must be provisioned through a reviewed release process. The script refuses to overwrite key or signature files. Key rotation and catalog freshness/anti-rollback policy still require release governance.

## Backup archive model

`backup_restore.py` provides a host-only bounded archive envelope. Restore checks metadata, image length and digest, then requires a verifier-issued descriptor for the exact identity before calling the repository transaction coordinator. It is not a device backup feature and does not provide removable-media I/O.

## Staged execution model

`staged_execution.py` models bounded staging and independent read-back SHA-256 verification. It deliberately refuses Direct execution. Its target protocol is a host-testable contract, not an ESP-IDF OTA adapter. The device bootloader selector remains disabled unless ESP-IDF secure signed-app verification is configured and provisioned.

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
