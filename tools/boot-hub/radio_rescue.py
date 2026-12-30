from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from datetime import datetime, timezone

FLASH_BYTES = 16 * 1024 * 1024
CHIP = "esp32s3"
FORMAT = "AMIR-RADIO-FULL-BACKUP"
SCHEMA = 2
_MAX_MANIFEST_BYTES = 16 * 1024


class RescueError(RuntimeError):
    pass


def _run_esptool(port: str, baud: int, *args: str) -> str:
    frozen = bool(getattr(sys, "frozen", False))
    esptool_exe = Path(getattr(sys, "_MEIPASS", Path(sys.executable).resolve().parent)) / "esptool.exe"
    command = [
        *([str(esptool_exe)] if frozen else [sys.executable, "-m", "esptool"]),
        "--chip", CHIP,
        "--port", port, "--baud", str(baud), *args,
    ]
    try:
        completed = subprocess.run(
            command, check=False, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, timeout=900,
        )
    except FileNotFoundError as exc:
        raise RescueError(f"Required rescue executable was not found: {esptool_exe if frozen else 'Python or the esptool module'}.") from exc
    except subprocess.TimeoutExpired as exc:
        raise RescueError("esptool timed out. Check the USB cable and radio power.") from exc
    if completed.returncode:
        raise RescueError(
            f"esptool failed with exit code {completed.returncode}.\n{completed.stdout}"
        )
    return completed.stdout


def _flash_size_from_output(output: str) -> int:
    match = re.search(r"Detected flash size:\s*(\d+)\s*MB", output, re.IGNORECASE)
    if not match:
        raise RescueError("Could not confirm physical Flash capacity from esptool flash-id.")
    return int(match.group(1)) * 1024 * 1024


def _mac_from_output(output: str) -> str:
    match = re.search(
        r"^\s*MAC:\s*((?:[0-9a-f]{2}:){5}[0-9a-f]{2})\s*$",
        output, re.IGNORECASE | re.MULTILINE,
    )
    if not match:
        raise RescueError("Could not read the ESP32-S3 base MAC address.")
    return match.group(1).upper()


def diagnose(port: str, baud: int = 460800) -> str:
    flash_output = _run_esptool(port, baud, "flash-id")
    capacity = _flash_size_from_output(flash_output)
    if capacity != FLASH_BYTES:
        raise RescueError(
            f"Expected 16 MiB Flash for this recovery profile, detected {capacity // (1024 * 1024)} MiB. No write was attempted."
        )
    mac_output = _run_esptool(port, baud, "read-mac")
    mac = _mac_from_output(mac_output)
    return f"{flash_output.rstrip()}\nMAC: {mac}"


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _manifest_path(image: Path) -> Path:
    return image.with_suffix(image.suffix + ".json")


def _atomic_publish(temp_path: Path, destination: Path) -> None:
    try:
        os.link(temp_path, destination)
    except FileExistsError:
        raise RescueError(f"Refusing to overwrite existing file: {destination}")
    finally:
        try:
            temp_path.unlink()
        except FileNotFoundError:
            pass


def create_full_backup(port: str, destination: Path, baud: int = 460800) -> dict:
    destination = destination.expanduser().resolve()
    manifest_path = _manifest_path(destination)
    if destination.exists() or manifest_path.exists():
        raise RescueError("Backup destination or its manifest already exists. Choose a new filename.")

    diag = diagnose(port, baud)
    chip_mac = _mac_from_output(diag)
    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=".amir-radio-", suffix=".bin", dir=destination.parent)
    os.close(fd)
    temp_image = Path(temp_name)
    published_image = False
    try:
        output = _run_esptool(
            port, baud, "read-flash", "0x0", hex(FLASH_BYTES), str(temp_image)
        )
        if temp_image.stat().st_size != FLASH_BYTES:
            raise RescueError(
                f"Read returned {temp_image.stat().st_size} bytes; expected exactly {FLASH_BYTES}. Backup rejected.\n{output}"
            )
        digest = _sha256(temp_image)
        manifest = {
            "format": FORMAT,
            "schema": SCHEMA,
            "chip": CHIP,
            "flash_bytes": FLASH_BYTES,
            "chip_mac": chip_mac,
            "flash_id_diagnostic": diag,
            "created_utc": datetime.now(timezone.utc).isoformat(),
            "image_file": destination.name,
            "sha256": digest,
            "read_command_output": output,
        }
        fd, temp_manifest_name = tempfile.mkstemp(
            prefix=".amir-radio-", suffix=".json", dir=destination.parent
        )
        temp_manifest = Path(temp_manifest_name)
        try:
            with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as stream:
                json.dump(manifest, stream, indent=2)
                stream.write("\n")
                stream.flush()
                os.fsync(stream.fileno())
            _atomic_publish(temp_image, destination)
            published_image = True
            _atomic_publish(temp_manifest, manifest_path)
        finally:
            try:
                temp_manifest.unlink()
            except FileNotFoundError:
                pass
        return manifest
    except Exception:
        if published_image:
            try:
                destination.unlink()
            except FileNotFoundError:
                pass
        raise
    finally:
        try:
            temp_image.unlink()
        except FileNotFoundError:
            pass


def verify_full_backup(image: Path) -> dict:
    image = image.expanduser().resolve()
    manifest_path = _manifest_path(image)
    if not image.is_file() or not manifest_path.is_file():
        raise RescueError("A full backup image and its matching .bin.json manifest are both required.")
    try:
        if manifest_path.stat().st_size > _MAX_MANIFEST_BYTES:
            raise RescueError("Backup manifest exceeds the 16 KiB safety limit.")
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except RescueError:
        raise
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise RescueError("Backup manifest is unreadable or malformed.") from exc
    required = {
        "format", "schema", "chip", "flash_bytes", "chip_mac", "created_utc",
        "image_file", "sha256", "flash_id_diagnostic", "read_command_output",
    }
    if not isinstance(manifest, dict) or set(manifest) != required:
        raise RescueError("Backup manifest fields do not match the supported schema.")
    if (
        manifest["format"] != FORMAT or manifest["schema"] != SCHEMA
        or manifest["chip"] != CHIP or manifest["flash_bytes"] != FLASH_BYTES
        or manifest["image_file"] != image.name
    ):
        raise RescueError("Backup manifest does not describe this 16 MiB ESP32-S3 image.")
    if not isinstance(manifest["chip_mac"], str) or not re.fullmatch(
        r"(?:[0-9A-F]{2}:){5}[0-9A-F]{2}", manifest["chip_mac"]
    ):
        raise RescueError("Backup manifest does not contain a valid ESP32-S3 MAC address.")
    if (
        not isinstance(manifest["created_utc"], str)
        or len(manifest["created_utc"]) > 64
        or not isinstance(manifest["flash_id_diagnostic"], str)
        or not 1 <= len(manifest["flash_id_diagnostic"]) <= 2048
        or not isinstance(manifest["read_command_output"], str)
        or len(manifest["read_command_output"]) > 8192
    ):
        raise RescueError("Backup manifest diagnostic metadata is invalid or exceeds its bounds.")
    try:
        created = datetime.fromisoformat(manifest["created_utc"].replace("Z", "+00:00"))
    except ValueError as exc:
        raise RescueError("Backup manifest creation timestamp is invalid.") from exc
    if created.tzinfo is None or created.utcoffset() != timezone.utc.utcoffset(created):
        raise RescueError("Backup manifest creation timestamp must be timezone-aware UTC.")
    if image.stat().st_size != FLASH_BYTES:
        raise RescueError(f"Backup is not exactly {FLASH_BYTES} bytes.")
    actual = _sha256(image)
    if (
        not isinstance(manifest["sha256"], str)
        or not re.fullmatch(r"[0-9a-fA-F]{64}", manifest["sha256"])
        or actual != manifest["sha256"].lower()
    ):
        raise RescueError("SHA-256 mismatch. Backup is corrupt or has been modified.")
    return manifest


def restore_full_flash(port: str, image: Path, baud: int = 460800, confirmed: bool = False) -> str:
    if not confirmed:
        raise RescueError("Full-flash restore requires the explicit confirmation flag.")
    manifest = verify_full_backup(image)
    diag = diagnose(port, baud)
    if _flash_size_from_output(diag) != manifest["flash_bytes"]:
        raise RescueError("Radio Flash capacity does not match the backup. No write was attempted.")
    if _mac_from_output(diag) != manifest["chip_mac"]:
        raise RescueError("Connected ESP32-S3 MAC does not match this backup. No write was attempted.")
    return _run_esptool(
        port, baud, "write-flash", "--flash-size", "16MB", "0x0",
        str(image.expanduser().resolve()),
    )


def inspect_partition_table(image: Path) -> list[dict]:
    """Read and validate the standard ESP-IDF partition table from a full backup."""
    image = image.expanduser().resolve()
    if not image.is_file() or image.stat().st_size != FLASH_BYTES:
        raise RescueError("Partition inspection requires an exact 16 MiB full-flash image.")
    table_offset = 0x8000
    table_bytes = 0xC00
    entry_bytes = 32
    entries: list[dict] = []
    entry_bytes_for_md5 = bytearray()
    md5_seen = False
    with image.open("rb") as stream:
        stream.seek(table_offset)
        raw_table = stream.read(table_bytes)
    if len(raw_table) != table_bytes:
        raise RescueError("Partition table region is truncated.")
    for position in range(0, table_bytes, entry_bytes):
        raw = raw_table[position:position + entry_bytes]
        magic = int.from_bytes(raw[0:2], "little")
        if magic == 0xFFFF:
            break
        if magic == 0xEBEB:  # ESP-IDF partition-table MD5 marker.
            expected_md5 = raw[2:18]
            if raw[18:] != b"\\xff" * 14:
                raise RescueError("Partition-table MD5 marker has invalid padding.")
            actual_md5 = hashlib.md5(entry_bytes_for_md5, usedforsecurity=False).digest()
            if actual_md5 != expected_md5:
                raise RescueError("Partition-table MD5 checksum mismatch.")
            md5_seen = True
            continue
        if magic != 0x50AA:
            raise RescueError(
                f"Invalid partition-table entry magic 0x{magic:04X} at flash offset 0x{table_offset + position:X}."
            )
        partition_type, subtype = raw[2], raw[3]
        offset = int.from_bytes(raw[4:8], "little")
        size = int.from_bytes(raw[8:12], "little")
        label_bytes = raw[12:28].split(b"\0", 1)[0]
        try:
            label = label_bytes.decode("ascii")
        except UnicodeDecodeError as exc:
            raise RescueError("Partition table contains a non-ASCII label.") from exc
        flags = int.from_bytes(raw[28:32], "little")
        if not label or size == 0:
            raise RescueError("Partition table contains an empty label or zero-sized partition.")
        if offset % 0x1000 or size % 0x1000:
            raise RescueError(f"Partition '{label}' is not 4 KiB aligned.")
        end = offset + size
        if end > FLASH_BYTES or end < offset:
            raise RescueError(f"Partition '{label}' extends beyond the detected 16 MiB flash image.")
        entry_bytes_for_md5.extend(raw)
        entries.append({
            "label": label,
            "type": partition_type,
            "subtype": subtype,
            "offset": offset,
            "size": size,
            "end": end,
            "flags": flags,
        })
    if not entries:
        raise RescueError("No valid ESP-IDF partitions were found at 0x8000.")
    labels = [entry["label"] for entry in entries]
    if len(labels) != len(set(labels)):
        raise RescueError("Partition table contains duplicate labels.")
    ordered = sorted(entries, key=lambda entry: entry["offset"])
    for previous, current in zip(ordered, ordered[1:]):
        if current["offset"] < previous["end"]:
            raise RescueError(
                f"Partitions '{previous['label']}' and '{current['label']}' overlap."
            )
    return ordered


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="AMIR RADIO RESCUE: verified full-flash backup and recovery for ATS Mini V4."
    )
    parser.add_argument("--port", help="USB serial port, e.g. COM3")
    parser.add_argument("--baud", type=int, default=460800)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("diagnose")
    inspect = commands.add_parser("inspect")
    inspect.add_argument("--image", type=Path, required=True)
    backup = commands.add_parser("backup")
    backup.add_argument("--output", type=Path, required=True)
    verify = commands.add_parser("verify")
    verify.add_argument("--image", type=Path, required=True)
    restore = commands.add_parser("restore")
    restore.add_argument("--image", type=Path, required=True)
    restore.add_argument("--confirm-full-flash-restore", action="store_true")
    commands.add_parser("install-boot-hub")
    args = parser.parse_args(argv)
    try:
        if args.baud < 9600:
            raise RescueError("Baud rate must be at least 9600.")
        if args.command == "inspect":
            entries = inspect_partition_table(args.image)
            print("Validated ESP-IDF partition table at 0x8000:")
            for entry in entries:
                print(
                    f"{entry['label']:<16} type={entry['type']} subtype=0x{entry['subtype']:02X} "
                    f"offset=0x{entry['offset']:06X} size=0x{entry['size']:06X} "
                    f"end=0x{entry['end']:06X} flags=0x{entry['flags']:08X}"
                )
            print("Read-only inspection complete. No device write was attempted.")
            return 0
        if args.command == "verify":
            manifest = verify_full_backup(args.image)
            print(f"Backup verified: {args.image}\nSHA-256: {manifest['sha256']}")
            return 0
        if args.command == "install-boot-hub":
            raise RescueError(
                "BOOT HUB installation is deliberately blocked: the current radio partition table has no bootctl or project_pool, the production layout is not approved, and no validated recovery-capable release package exists. Installing now could overwrite the only known-good receiver. No device write was attempted."
            )
        if not args.port:
            raise RescueError("--port is required for device operations.")
        if args.command == "diagnose":
            print(diagnose(args.port, args.baud))
        elif args.command == "backup":
            manifest = create_full_backup(args.port, args.output, args.baud)
            print(f"Full 16 MiB backup created: {args.output}")
            print(f"SHA-256: {manifest['sha256']}")
        elif args.command == "restore":
            print(restore_full_flash(
                args.port, args.image, args.baud,
                confirmed=args.confirm_full_flash_restore,
            ))
            print("Full-flash restore command completed. Power-cycle and verify the receiver.")
    except (OSError, RescueError, ValueError) as exc:
        print(f"AMIR RADIO RESCUE: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
