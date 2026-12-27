# AMIR BOOT HUB host-side tools

## Partition audit

`partition_audit.py` is a read-only CSV validator. It checks flash bounds, overlap, labels, and alignment.

```powershell
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16 --json
```

## Project allocation planner

`project_allocator.py` is a pure planning module. It chooses the smallest compatible empty app slot, preserves the existing project during a side-by-side update, and refuses destructive in-place updates unless the caller explicitly opts in. It does not access flash and does not perform downloads or writes.

## Tests

```powershell
python -m unittest discover -s tools/boot-hub/tests -v
```

All modules are host-side development foundations, not a flash-ready installer.
