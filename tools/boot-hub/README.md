# AMIR BOOT HUB host-side tools

## Architecture decision record

The project-storage alternatives and their capacity implications are tracked in [`ADR-0001-project-storage-architecture.md`](../../boot-hub/ADR-0001-project-storage-architecture.md). Its status is **Proposed, not accepted**. The host app-slot allocator remains an Alternative A prototype; do not connect it to runtime until the project owner selects an architecture.

Catalog authenticity, package verification and fail-closed installation requirements are documented in [`CATALOG_TRUST_MODEL.md`](../../boot-hub/CATALOG_TRUST_MODEL.md). This is a requirements document, not an implemented verifier.

## Partition audit

`partition_audit.py` is a read-only CSV validator. It checks flash bounds, overlap, labels, and alignment.

```powershell
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16 --json
```

## Project allocation planner

`project_allocator.py` is a pure planning module. It chooses the smallest compatible empty app slot, preserves the existing project during a side-by-side update, and refuses destructive in-place updates unless the caller explicitly opts in. It rejects duplicate slot/partition/install IDs, invalid slot metadata, and overlapping app ranges within one board profile. It does not read the device partition table, establish physical flash capacity, access flash, or perform downloads/writes. The caller must supply a trusted, device-derived slot inventory.

## Install transaction model

`install_transaction.py` is a host-testable state machine for the required install order: download, verify size/hash/signature/board/image header, write, read back, then commit the project registry. It validates transaction metadata and rejects malformed digest text, inconsistent in-place/preserved-slot claims, and non-boolean verifier results. The hash/signature/board/image checks are still supplied results: this module does not calculate SHA-256, verify signatures, parse ESP images, persist transaction state, or recover an interrupted write. It performs no network, storage, or flash I/O.

## Boot control model

`boot_control.py` models two-copy CRC-protected boot metadata, sequence-based record selection, one-shot project launch requests, and reset reconciliation. It deliberately does not assume that a power-on or software reset proves a third-party project is faulty. This is a host-side model; the target NVS/raw-flash backend and actual bootloader handoff are not implemented yet.

## Tests

```powershell
python -m unittest discover -s tools/boot-hub/tests -v
```

The host-side tools are development foundations, not a flash-ready installer.
