from __future__ import annotations

import argparse
import csv
import json
import re
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Iterable


DEFAULT_TABLE_OFFSET = 0x8000
DEFAULT_TABLE_SIZE = 0x1000
BOOTLOADER_RESERVED_END = DEFAULT_TABLE_OFFSET
APP_ALIGNMENT = 0x10000
DATA_ALIGNMENT = 0x1000


class PartitionAuditError(ValueError):
    pass


@dataclass(frozen=True)
class Partition:
    name: str
    kind: str
    subtype: str
    offset: int
    size: int
    flags: str = ""

    @property
    def end(self) -> int:
        return self.offset + self.size


def parse_size(value: str) -> int:
    text = value.strip().upper().replace("_", "")
    match = re.fullmatch(r"(0X[0-9A-F]+|[0-9]+(?:\.[0-9]+)?)([KMG]?)", text)
    if not match:
        raise PartitionAuditError(f"Invalid size/offset value: {value!r}")
    number, suffix = match.groups()
    base = int(number, 16) if number.startswith("0X") else float(number)
    multiplier = {"": 1, "K": 1024, "M": 1024**2, "G": 1024**3}[suffix]
    result = int(base * multiplier)
    if result <= 0:
        raise PartitionAuditError(f"Size/offset must be positive: {value!r}")
    return result


def read_partition_csv(path: Path) -> list[Partition]:
    partitions: list[Partition] = []
    with path.open("r", encoding="utf-8-sig", newline="") as stream:
        for line_number, row in enumerate(csv.reader(stream), start=1):
            if not row or not any(cell.strip() for cell in row):
                continue
            if row[0].lstrip().startswith("#"):
                continue
            if len(row) < 5:
                raise PartitionAuditError(f"Line {line_number}: expected at least 5 CSV columns")
            name, kind, subtype, offset_text, size_text = (cell.strip() for cell in row[:5])
            flags = row[5].strip() if len(row) > 5 else ""
            if not name or not kind or not subtype:
                raise PartitionAuditError(f"Line {line_number}: name, type, and subtype are required")
            if offset_text.upper() in {"", "N/A"} or size_text.upper() in {"", "N/A"}:
                raise PartitionAuditError(
                    f"Line {line_number}: explicit offset and size are required for audit"
                )
            partitions.append(
                Partition(name, kind.lower(), subtype.lower(), parse_size(offset_text), parse_size(size_text), flags)
            )
    return partitions


def audit_partitions(
    partitions: Iterable[Partition],
    flash_size: int,
    table_offset: int = DEFAULT_TABLE_OFFSET,
    table_size: int = DEFAULT_TABLE_SIZE,
    factory_manager_image_size: int | None = None,
) -> dict:
    entries = list(partitions)
    errors: list[str] = []
    warnings: list[str] = []
    names: set[str] = set()

    if flash_size <= 0:
        raise PartitionAuditError("Flash size must be positive")

    reserved = [
        {"name": "bootloader_reserved", "start": 0, "end": table_offset},
        {"name": "partition_table_reserved", "start": table_offset, "end": table_offset + table_size},
    ]

    for item in entries:
        if item.name in names:
            errors.append(f"Duplicate partition label: {item.name}")
        names.add(item.name)
        if item.offset < table_offset + table_size and item.end > table_offset:
            errors.append(f"{item.name}: overlaps the partition-table reserved region")
        if item.offset < BOOTLOADER_RESERVED_END and item.end > 0:
            errors.append(f"{item.name}: overlaps the primary bootloader reserved region")
        if item.end > flash_size:
            errors.append(
                f"{item.name}: ends at 0x{item.end:X}, beyond flash limit 0x{flash_size:X}"
            )
        if item.kind == "app" and item.offset % APP_ALIGNMENT:
            errors.append(f"{item.name}: app offset is not 0x10000 aligned")
        if item.kind == "data" and item.offset % DATA_ALIGNMENT:
            errors.append(f"{item.name}: data offset is not 0x1000 aligned")
        if item.size % DATA_ALIGNMENT:
            errors.append(f"{item.name}: size is not 0x1000 aligned")

    ordered = sorted(entries, key=lambda p: (p.offset, p.end, p.name))
    for previous, current in zip(ordered, ordered[1:]):
        if current.offset < previous.end:
            errors.append(
                f"Overlap: {previous.name} [0x{previous.offset:X},0x{previous.end:X}) "
                f"and {current.name} [0x{current.offset:X},0x{current.end:X})"
            )

    occupied = sum(item.size for item in entries)
    gaps: list[dict] = []
    cursor = table_offset + table_size
    for item in ordered:
        if item.offset > cursor:
            gaps.append({"start": cursor, "end": item.offset, "size": item.offset - cursor})
        cursor = max(cursor, item.end)
    if cursor < flash_size:
        gaps.append({"start": cursor, "end": flash_size, "size": flash_size - cursor})

    app_partitions = [
        item for item in ordered if item.kind == "app"
    ]
    if not app_partitions:
        warnings.append("No application partitions were found.")
    factory_apps = [item for item in app_partitions if item.subtype == "factory"]
    if factory_apps:
        if len(factory_apps) != 1:
            errors.append("Exactly one Factory app is required for the BOOT HUB manager layout.")
        elif factory_manager_image_size is None:
            warnings.append(
                "A Factory app exists, but no BOOT HUB manager image was supplied for capacity verification."
            )
        elif factory_manager_image_size <= 0 or factory_manager_image_size > factory_apps[0].size:
            errors.append(
                f"BOOT HUB manager image ({factory_manager_image_size} bytes) does not fit "
                f"Factory partition ({factory_apps[0].size} bytes)."
            )

    # The same manager image must also fit the rollback OTA0 slot. A valid
    # Factory fit alone is insufficient for a rollback-capable layout.
    ota0_apps = [item for item in app_partitions if item.subtype == "ota_0"]
    if factory_manager_image_size is not None and ota0_apps:
        if len(ota0_apps) != 1:
            errors.append("Exactly one OTA0 app is required when checking the BOOT HUB manager image.")
        elif factory_manager_image_size <= 0 or factory_manager_image_size > ota0_apps[0].size:
            errors.append(
                f"BOOT HUB manager image ({factory_manager_image_size} bytes) does not fit "
                f"OTA0 partition ({ota0_apps[0].size} bytes)."
            )

    # The same manager image must also fit the rollback OTA0 slot. A valid
    # Factory fit alone is insufficient for a rollback-capable layout.
    ota0_apps = [item for item in app_partitions if item.subtype == "ota_0"]
    if factory_manager_image_size is not None and ota0_apps:
        if len(ota0_apps) != 1:
            errors.append("Exactly one OTA0 app is required when checking the BOOT HUB manager image.")
        elif factory_manager_image_size <= 0 or factory_manager_image_size > ota0_apps[0].size:
            errors.append(
                f"BOOT HUB manager image ({factory_manager_image_size} bytes) does not fit "
                f"OTA0 partition ({ota0_apps[0].size} bytes)."
            )
    if flash_size > 8 * 1024 * 1024 and max((item.end for item in entries), default=0) <= 8 * 1024 * 1024:
        warnings.append(
            "The table leaves the upper flash region unpartitioned. It is not project storage until a validated migration assigns it."
        )

    return {
        "flash_size_bytes": flash_size,
        "flash_size_hex": f"0x{flash_size:X}",
        "partition_count": len(entries),
        "app_partition_count": len(app_partitions),
        "assigned_partition_bytes": occupied,
        "assigned_partition_bytes_hex": f"0x{occupied:X}",
        "unassigned_gaps": gaps,
        "partitions": [asdict(item) | {"end": item.end} for item in ordered],
        "errors": errors,
        "warnings": warnings,
        "valid": not errors,
        "reserved_regions": reserved,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Read-only ESP32 partition CSV auditor.")
    parser.add_argument("--csv", required=True, type=Path, help="Partition CSV to inspect.")
    parser.add_argument(
        "--flash-mb", nargs="+", type=int, default=[8, 16],
        help="One or more candidate flash capacities in MiB (default: 8 16).",
    )
    parser.add_argument("--factory-manager-image", type=Path, help="Built BOOT HUB manager .bin to verify against Factory and OTA0 app partitions.")
    parser.add_argument("--json", action="store_true", help="Emit JSON instead of text.")
    args = parser.parse_args()

    try:
        partitions = read_partition_csv(args.csv)
        manager_image_size = args.factory_manager_image.stat().st_size if args.factory_manager_image else None
        reports = [
            audit_partitions(partitions, flash_mb * 1024 * 1024, factory_manager_image_size=manager_image_size)
            for flash_mb in args.flash_mb
        ]
    except (OSError, PartitionAuditError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2

    if args.json:
        print(json.dumps(reports, indent=2))
    else:
        for report in reports:
            print(
                f"Flash {report['flash_size_hex']}: "
                f"{'VALID' if report['valid'] else 'INVALID'}"
            )
            print(
                f"  Partitions: {report['partition_count']} "
                f"(apps: {report['app_partition_count']})"
            )
            print(f"  Assigned partition bytes: {report['assigned_partition_bytes_hex']}")
            for gap in report["unassigned_gaps"]:
                print(
                    f"  Unassigned: 0x{gap['start']:X}-0x{gap['end']:X} "
                    f"({gap['size']} bytes)"
                )
            for warning in report["warnings"]:
                print(f"  WARNING: {warning}")
            for error in report["errors"]:
                print(f"  ERROR: {error}")
    return 0 if all(report["valid"] for report in reports) else 1


if __name__ == "__main__":
    raise SystemExit(main())
