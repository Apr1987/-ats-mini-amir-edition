from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

TOOL_VERSION = "0.1.0"
CHIP = "esp32s3"


class ToolError(RuntimeError):
    pass


def run_esptool(port: str, *args: str) -> str:
    command = [sys.executable, "-m", "esptool", "--chip", CHIP, "--port", port, *args]
    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", errors="replace")
    output = (result.stdout or "") + (result.stderr or "")
    if result.returncode:
        raise ToolError(f"esptool failed ({result.returncode}):\n{output.strip()}")
    return output


def parse_flash_size(output: str) -> int:
    match = re.search(r"Detected flash size:\s*(\d+)\s*(MB|KB|B)", output, re.IGNORECASE)
    if not match:
        raise ToolError("Could not determine flash capacity from esptool output.")
    value = int(match.group(1))
    unit = match.group(2).upper()
    return value * {"MB": 1024 * 1024, "KB": 1024, "B": 1}[unit]


def parse_mac(output: str) -> str:
    match = re.search(r"\bMAC:\s*([0-9a-f]{2}(?::[0-9a-f]{2}){5})", output, re.IGNORECASE)
    if not match:
        raise ToolError("Could not read the chip MAC address.")
    return match.group(1).lower()


def identify(port: str) -> dict[str, Any]:
    chip_output = run_esptool(port, "chip-id")
    mac_output = run_esptool(port, "read-mac")
    flash_output = run_esptool(port, "flash-id")
    return {
        "chip": CHIP,
        "chip_info": chip_output.strip(),
        "mac": parse_mac(mac_output),
        "flash_info": flash_output.strip(),
        "flash_size_bytes": parse_flash_size(flash_output),
    }


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def write_manifest(backup: Path, device: dict[str, Any], profile: str) -> Path:
    manifest = {
        "format": "amir-boot-hub-backup",
        "schema_version": 1,
        "tool_version": TOOL_VERSION,
        "created_at": datetime.now(timezone.utc).isoformat(),
        "board": "ATS Mini V4",
        "memory_profile": profile,
        "chip": device["chip"],
        "mac": device["mac"],
        "flash_size_bytes": device["flash_size_bytes"],
        "backup_offset": 0,
        "backup_length": backup.stat().st_size,
        "sha256": sha256_file(backup),
        "scope": "full-flash",
        "flash_info": device["flash_info"],
    }
    manifest_path = backup.with_suffix(backup.suffix + ".json")
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest_path


def load_and_verify_backup(manifest_path: Path) -> tuple[dict[str, Any], Path]:
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ToolError(f"Cannot read backup manifest: {exc}") from exc

    if manifest.get("format") != "amir-boot-hub-backup" or manifest.get("schema_version") != 1:
        raise ToolError("Unsupported backup manifest format.")
    backup = manifest_path.with_name(manifest_path.name.removesuffix(".json"))
    if not backup.is_file():
        raise ToolError(f"Backup image not found: {backup}")
    actual_length = backup.stat().st_size
    if actual_length != manifest.get("backup_length"):
        raise ToolError("Backup length does not match its manifest.")
    actual_hash = sha256_file(backup)
    if actual_hash.lower() != str(manifest.get("sha256", "")).lower():
        raise ToolError("Backup SHA-256 does not match its manifest.")
    if manifest.get("scope") != "full-flash" or manifest.get("backup_offset") != 0:
        raise ToolError("Only complete full-flash backups are supported by this initial tool.")
    return manifest, backup


def cmd_detect(args: argparse.Namespace) -> None:
    device = identify(args.port)
    print(json.dumps(device, indent=2))


def cmd_backup(args: argparse.Namespace) -> None:
    device = identify(args.port)
    if args.profile not in ("ospi", "qspi"):
        raise ToolError("Select the memory profile explicitly: --profile ospi or --profile qspi.")

    target = Path(args.output).expanduser().resolve()
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.exists() or target.with_suffix(target.suffix + ".json").exists():
        raise ToolError("Output already exists. Choose a new filename; backups are never overwritten.")

    print(f"Reading {device['flash_size_bytes']} bytes from {device['mac']}...")
    run_esptool(args.port, "read-flash", "0", "ALL", str(target))
    actual_length = target.stat().st_size
    if actual_length != device["flash_size_bytes"]:
        target.unlink(missing_ok=True)
        raise ToolError(
            f"Incomplete flash read: expected {device['flash_size_bytes']} bytes, got {actual_length}."
        )

    manifest_path = write_manifest(target, device, args.profile)
    # Re-open and verify the saved image before reporting success.
    load_and_verify_backup(manifest_path)
    print(f"Backup verified: {target}")
    print(f"Manifest: {manifest_path}")
    print(f"SHA-256: {sha256_file(target)}")
    print("Keep this backup private: it may contain device-specific settings and credentials.")


def cmd_verify(args: argparse.Namespace) -> None:
    manifest, backup = load_and_verify_backup(Path(args.manifest).expanduser().resolve())
    print(f"Backup OK: {backup}")
    print(f"Board: {manifest.get('board')} / {manifest.get('memory_profile')}")
    print(f"Chip: {manifest.get('chip')} / MAC: {manifest.get('mac')}")
    print(f"Flash bytes: {manifest.get('flash_size_bytes')}")
    print(f"SHA-256: {manifest.get('sha256')}")


def cmd_restore(args: argparse.Namespace) -> None:
    manifest, backup = load_and_verify_backup(Path(args.manifest).expanduser().resolve())
    device = identify(args.port)

    if manifest.get("chip") != CHIP or device["chip"] != CHIP:
        raise ToolError("Chip family mismatch. Restore cancelled.")
    if manifest.get("mac") != device["mac"]:
        raise ToolError("This backup belongs to a different device. Restore cancelled.")
    if manifest.get("flash_size_bytes") != device["flash_size_bytes"]:
        raise ToolError("Flash capacity mismatch. Restore cancelled.")
    if backup.stat().st_size != device["flash_size_bytes"]:
        raise ToolError("Backup is not an exact full-flash image. Restore cancelled.")

    if not args.experimental_enable_restore:
        raise ToolError("Restore is experimental and disabled by default. Physical ATS Mini V4 validation is required.")

    required = f"RESTORE {device['mac']}"
    if args.confirm != required:
        raise ToolError(f"Destructive restore blocked. Re-run with --confirm \"{required}\".")

    print("Restoring the complete flash image. Do not disconnect USB or power.")
    run_esptool(args.port, "write-flash", "0", str(backup))
    print("Write completed. Performing read-back verification...")
    run_esptool(args.port, "verify-flash", "0", str(backup))
    print("Full-flash restore and verification completed.")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="amir-boot-tool",
        description="AMIR BOOT HUB initial detector, full-flash backup, verifier, and recovery CLI.",
    )
    sub = parser.add_subparsers(dest="command", required=True)

    detect = sub.add_parser("detect", help="Read ESP32-S3 identity and flash information.")
    detect.add_argument("--port", required=True, help="Serial port, e.g. COM5.")
    detect.set_defaults(func=cmd_detect)

    backup = sub.add_parser("backup", help="Create and verify a full-flash backup.")
    backup.add_argument("--port", required=True)
    backup.add_argument("--profile", required=True, choices=("ospi", "qspi"))
    backup.add_argument("--output", required=True, help="New .bin output path.")
    backup.set_defaults(func=cmd_backup)

    verify = sub.add_parser("verify", help="Verify a backup image against its JSON manifest.")
    verify.add_argument("--manifest", required=True, help="Path to the .bin.json manifest.")
    verify.set_defaults(func=cmd_verify)

    restore = sub.add_parser("restore", help="Restore an exact full-flash backup to its original device.")
    restore.add_argument("--port", required=True)
    restore.add_argument("--manifest", required=True)
    restore.add_argument("--confirm", default="", help="Must equal: RESTORE followed by the device MAC.")
    restore.add_argument(
        "--experimental-enable-restore",
        action="store_true",
        help="Explicitly enable the unvalidated development restore path.",
    )
    restore.add_argument(
        "--experimental-enable-restore",
        action="store_true",
        help="Explicitly enable the unvalidated development restore path.",
    )
    restore.set_defaults(func=cmd_restore)

    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    try:
        args.func(args)
        return 0
    except (ToolError, OSError, subprocess.SubprocessError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
