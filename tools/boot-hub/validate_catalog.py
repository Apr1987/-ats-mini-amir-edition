from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

from jsonschema import Draft202012Validator, FormatChecker


def validate_catalog(catalog: Any, schema: dict[str, Any]) -> list[str]:
    """Validate JSON Schema constraints plus cross-field catalog invariants."""
    validator = Draft202012Validator(schema, format_checker=FormatChecker())
    errors = sorted(
        validator.iter_errors(catalog),
        key=lambda error: tuple(str(part) for part in error.absolute_path),
    )
    messages = [
        f"{'/'.join(str(part) for part in error.absolute_path) or '<root>'}: {error.message}"
        for error in errors
    ]

    sequence = catalog.get("catalog_sequence") if isinstance(catalog, dict) else None
    sequence_valid = (
        isinstance(sequence, str) and sequence.isascii() and sequence.isdigit()
        and (sequence == "0" or not sequence.startswith("0"))
        and len(sequence) <= 20 and int(sequence) <= (1 << 64) - 1
    )
    if isinstance(catalog, dict) and not sequence_valid:
        messages.append("<root>: catalog_sequence must be an exact uint64 decimal string")
    # Treat network/file JSON as untrusted input. Schema errors should be
    # returned to the caller, never followed by a validator crash.
    projects = catalog.get("projects", []) if isinstance(catalog, dict) else []
    if not isinstance(projects, list):
        return messages

    seen_project_ids: set[str] = set()
    for project_index, project in enumerate(projects):
        if not isinstance(project, dict):
            continue
        project_id = project.get("id")
        if isinstance(project_id, str):
            if project_id in seen_project_ids:
                messages.append(
                    f"projects/{project_index}: duplicate project ID {project_id!r}"
                )
            seen_project_ids.add(project_id)
        if project.get("status") != "installable":
            continue
        if not sequence_valid or sequence == "0":
            messages.append(
                f"projects/{project_index}: installable catalogs require a positive authenticated catalog_sequence"
            )

        variants = project.get("variants", [])
        assets = project.get("assets", [])
        if isinstance(assets, list):
            asset_variants = [
                asset.get("variant")
                for asset in assets
                if isinstance(asset, dict)
            ]
        else:
            asset_variants = []

        valid_variants = [value for value in variants if isinstance(value, str)] \
            if isinstance(variants, list) else []
        valid_asset_variants = [
            value for value in asset_variants if isinstance(value, str)
        ]

        if len(valid_asset_variants) != len(set(valid_asset_variants)):
            messages.append(f"projects/{project_index}: duplicate asset variant")
        if (
            isinstance(variants, list)
            and isinstance(assets, list)
            and len(valid_variants) == len(variants)
            and len(valid_asset_variants) == len(asset_variants)
            and set(valid_asset_variants) != set(valid_variants)
        ):
            messages.append(
                f"projects/{project_index}: installable asset variants must exactly match project variants"
            )

        protocol_min = project.get("installer_protocol_min")
        protocol_max = project.get("installer_protocol_max")
        if (
            type(protocol_min) is int
            and type(protocol_max) is int
            and protocol_min > protocol_max
        ):
            messages.append(
                f"projects/{project_index}: installer_protocol_min exceeds installer_protocol_max"
            )

    return messages


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate the BOOT HUB firmware catalog."
    )
    parser.add_argument("--catalog", type=Path, default=Path("boot-hub/catalog.json"))
    parser.add_argument("--schema", type=Path, default=Path("boot-hub/catalog.schema.json"))
    args = parser.parse_args()

    schema = json.loads(args.schema.read_text(encoding="utf-8"))
    catalog = json.loads(args.catalog.read_text(encoding="utf-8"))
    Draft202012Validator.check_schema(schema)
    errors = validate_catalog(catalog, schema)
    if errors:
        for error in errors:
            print(f"ERROR: {error}")
        return 1
    print(f"Catalog valid: {len(catalog.get('projects', []))} project entries.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
