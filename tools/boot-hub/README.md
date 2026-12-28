# AMIR BOOT HUB host-side tools

## Architecture decision record

The project-storage alternatives and their capacity implications are tracked in [`ADR-0001-project-storage-architecture.md`](../../boot-hub/ADR-0001-project-storage-architecture.md). Its status is **Proposed, not accepted**. The host app-slot allocator remains an Alternative A prototype; do not connect it to runtime until the project owner selects an architecture.

Catalog authenticity, package verification and fail-closed installation requirements are documented in [`CATALOG_TRUST_MODEL.md`](../../boot-hub/CATALOG_TRUST_MODEL.md). The pinned ESP-IDF 5.5.6 source audit identifies esp_image_verify() over a raw flash extent as a candidate for verifying signed app images in a data pool; this is a research finding, not an implemented verifier or approved Kconfig change.

## Partition audit

`partition_audit.py` is a read-only CSV validator. It checks flash bounds, overlap, labels, and alignment.

```powershell
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16 --json
```

## Project allocation planner

`project_allocator.py` is a pure planning module. It accepts only an immutable `VerifiedPackageDescriptor` carrying a verifier-issued receipt bound to the exact project/version/board/size/digest/format/protocol identity. It chooses the smallest compatible empty app slot, preserves the existing project during a side-by-side update, and refuses destructive in-place updates unless the caller explicitly opts in. It rejects duplicate slot/partition/install IDs, invalid slot metadata, and overlapping app ranges within one board profile. It does not read the device partition table, establish physical flash capacity, access flash, or perform downloads/writes. The caller must supply a trusted, device-derived slot inventory.

## Install transaction model

`install_transaction.py` is a host-testable state machine for the required install order: authenticate the signed manifest, download to staging, verify size/hash/signature/board/image header, write, read back, then commit the project registry. It requires an `AuthenticatedPackageManifest` before download and a verifier-issued `VerifiedPackageDescriptor` after download, rejecting any identity mismatch. The SHA-256/board/image checks remain adapter results: this module does not calculate SHA-256, verify signatures, parse ESP images, persist transaction state, or recover an interrupted write. Signature acceptance is represented by the verifier-issued receipt, not a caller-provided `signature_valid` Boolean. It performs no network, storage, or flash I/O.

## Boot control model

`boot_control.py` models two-copy CRC-protected boot metadata, sequence-based record selection, one-shot project launch requests, and reset reconciliation. It deliberately does not assume that a power-on or software reset proves a third-party project is faulty. This is a host-side model; the target NVS/raw-flash backend and actual bootloader handoff are not implemented yet.

## Tests

```powershell
python -m unittest discover -s tools/boot-hub/tests -v
```

`verified_package.py` supplies separate host-side immutable `AuthenticatedPackageManifest` and `VerifiedPackageDescriptor` types, with distinct receipt scopes for signed-manifest authentication and downloaded package-byte verification. The intended lifecycle is: authenticate the signed manifest before download, stage the package in non-executable storage, verify the exact staged bytes, then issue the descriptor used by the allocator and write transaction. Its private issuance seam is not cryptographic security: Python code can bypass module privacy, so the future device adapter must issue receipts only after verifying the exact staged bytes against an approved trust anchor. No cryptographic verifier or device installation path exists yet.

The host-side tools are development foundations, not a flash-ready installer.
