# AMIR BOOT HUB partition audit

This is a read-only development utility. It parses an ESP-IDF / Arduino-ESP32 partition CSV and reports overlaps, alignment issues, flash-boundary violations, app-slot count, and unassigned address ranges.

It does **not** generate or flash a new partition table. Unassigned flash is not considered usable project storage.

## Run

From the repository root:

```powershell
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16
```

JSON output:

```powershell
python tools/boot-hub/partition_audit.py --csv ats-mini/partitions.csv --flash-mb 8 16 --json
```

Run unit tests:

```powershell
python -m unittest discover -s tools/boot-hub/tests -v
```

The current receiver partition table is expected to fit its configured 8 MiB region. When compared against a 16 MiB candidate, the upper region is reported as unassigned, not free storage. Physical ATS Mini V4 flash identification and a verified full-flash backup are still required before any migration design can be approved.

## Current audit finding

The checked-in receiver table declares seven partitions and ends at 0x800000. It fits the current 8 MiB build profile. If the physical flash is 16 MiB, the upper 8 MiB remains unassigned by this table and must not be used until a separately validated migration is designed. The utility is read-only.
