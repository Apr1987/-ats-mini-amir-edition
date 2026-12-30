from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import struct
import sys
import tempfile

from usb_backup_protocol import (
    Frame, FrameType, MAX_BACKUP_BYTES, MAX_PAYLOAD,
    UsbProtocolError, read_frame, write_frame, require_ack,
)

_DATA_BYTES = MAX_PAYLOAD
_BACKUP_PREFIX = struct.Struct(">8sI")
_BACKUP_MAGIC = b"AMIRBKP1"
_MAX_IMAGE_BYTES = 6 * 1024 * 1024
_PROJECT_ID = re.compile(r"^[a-z0-9](?:[a-z0-9-]{0,29}[a-z0-9])$")
_VERSION = re.compile(r"^[A-Za-z0-9._+-]{1,24}$")
_HEX_SHA256 = re.compile(r"^[0-9a-fA-F]{64}$")


def validate_backup_file(source: Path, expected_project_id: str | None = None) -> int:
    """Check envelope structure and image digest; this is not package authentication."""
    with source.open("rb") as backup:
        prefix = backup.read(_BACKUP_PREFIX.size)
        if len(prefix) != _BACKUP_PREFIX.size:
            raise ValueError("Backup envelope is truncated.")
        magic, header_size = _BACKUP_PREFIX.unpack(prefix)
        if magic != _BACKUP_MAGIC or not 1 <= header_size <= 4096:
            raise ValueError("Backup envelope magic or metadata length is invalid.")
        encoded_header = backup.read(header_size)
        if len(encoded_header) != header_size:
            raise ValueError("Backup metadata is truncated.")

        def reject_duplicate_keys(pairs):
            result = {}
            for key, value in pairs:
                if key in result:
                    raise ValueError("duplicate metadata key")
                result[key] = value
            return result

        try:
            header = json.loads(
                encoded_header.decode("utf-8"),
                object_pairs_hook=reject_duplicate_keys,
            )
        except (UnicodeDecodeError, json.JSONDecodeError, ValueError) as exc:
            raise ValueError("Backup metadata is malformed.") from exc
        expected = {
            "schema", "project_id", "version", "board_variant",
            "image_size_bytes", "sha256", "image_format",
            "minimum_manager_protocol",
        }
        if not isinstance(header, dict) or set(header) != expected:
            raise ValueError("Backup metadata fields are invalid.")
        if (
            type(header["schema"]) is not int or header["schema"] != 1
            or not isinstance(header["project_id"], str)
            or not _PROJECT_ID.fullmatch(header["project_id"])
            or not isinstance(header["version"], str)
            or not _VERSION.fullmatch(header["version"])
            or not isinstance(header["board_variant"], str)
            or header["board_variant"] not in {"ospi", "qspi"}
            or type(header["image_size_bytes"]) is not int
            or not 4 <= header["image_size_bytes"] <= _MAX_IMAGE_BYTES
            or (header["image_size_bytes"] & 3) != 0
            or not isinstance(header["sha256"], str)
            or not _HEX_SHA256.fullmatch(header["sha256"])
            or header["image_format"] != "esp32-app-v1"
            or type(header["minimum_manager_protocol"]) is not int
            or not 0 <= header["minimum_manager_protocol"] <= 1
        ):
            raise ValueError("Backup metadata values are invalid.")
        if expected_project_id is not None and header["project_id"] != expected_project_id:
            raise ValueError("Backup project ID does not match the requested project.")
        image_size = header["image_size_bytes"]
        if source.stat().st_size != _BACKUP_PREFIX.size + header_size + image_size:
            raise ValueError("Backup image length does not match metadata.")
        digest = hashlib.sha256()
        remaining = image_size
        while remaining:
            chunk = backup.read(min(_DATA_BYTES, remaining))
            if not chunk:
                raise ValueError("Backup image is truncated.")
            digest.update(chunk)
            remaining -= len(chunk)
        if digest.hexdigest() != header["sha256"].lower():
            raise ValueError("Backup image digest verification failed.")
    return source.stat().st_size


def _serial(port_name: str, baud: int, timeout: float):
    try:
        import serial
    except ImportError as exc:
        raise RuntimeError("Install pyserial with: python -m pip install pyserial") from exc
    return serial.Serial(port=port_name, baudrate=baud, timeout=timeout, write_timeout=timeout)


def _raise_device_error(frame) -> None:
    if frame.kind == FrameType.ERROR:
        message = frame.payload.decode("utf-8", errors="replace")[:200]
        raise UsbProtocolError(message or "Device rejected the USB operation.")


def download_backup(port, project_id: str, destination: Path) -> int:
    encoded_id = project_id.encode("ascii", errors="strict")
    if not 2 <= len(encoded_id) <= 31 or any(
        not (b in b"abcdefghijklmnopqrstuvwxyz0123456789-") for b in encoded_id
    ):
        raise ValueError("Project ID must be 2-31 lowercase ASCII letters, digits or hyphens.")
    destination = destination.expanduser().resolve()
    # Fail before asking the device to stream megabytes when the target is
    # already present. The final atomic hard-link still closes the race.
    if destination.exists():
        raise FileExistsError(destination)
    write_frame(port, Frame(FrameType.GET_BACKUP, 0, encoded_id))
    info = read_frame(port)
    _raise_device_error(info)
    if info.kind != FrameType.BACKUP_INFO or info.sequence != 0 or len(info.payload) != 4:
        raise UsbProtocolError("Device did not return a valid backup size.")
    total = struct.unpack(">I", info.payload)[0]
    if not 1 <= total <= MAX_BACKUP_BYTES:
        raise UsbProtocolError("Device backup size is outside the supported bound.")

    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary_name = tempfile.mkstemp(prefix=".amir-backup-", dir=destination.parent)
    received = 0
    sequence = 1
    try:
        with os.fdopen(fd, "wb") as output:
            while received < total:
                frame = read_frame(port)
                _raise_device_error(frame)
                expected = min(_DATA_BYTES, total - received)
                if frame.kind != FrameType.BACKUP_DATA or frame.sequence != sequence:
                    raise UsbProtocolError("Backup data frame is out of order.")
                if len(frame.payload) != expected:
                    raise UsbProtocolError("Backup data frame has an unexpected length.")
                output.write(frame.payload)
                received += len(frame.payload)
                write_frame(port, Frame(FrameType.ACK, sequence))
                sequence += 1
            end = read_frame(port)
            _raise_device_error(end)
            if end.kind != FrameType.BACKUP_END or end.sequence != sequence:
                raise UsbProtocolError("Device did not terminate the backup stream correctly.")
            output.flush()
            os.fsync(output.fileno())
        # Reject malformed/corrupt device output before publishing a backup.
        validate_backup_file(Path(temporary_name), expected_project_id=project_id)
        # Publish without replacing an existing backup. A hard-link creation is
        # atomic and fails if the destination already exists; same-directory
        # temporary files guarantee the same filesystem.
        os.link(temporary_name, destination)
        os.unlink(temporary_name)
    except Exception:
        try:
            os.unlink(temporary_name)
        except FileNotFoundError:
            pass
        raise
    return received


def upload_backup(port, source: Path) -> int:
    source = source.expanduser().resolve()
    size = source.stat().st_size
    if not 1 <= size <= MAX_BACKUP_BYTES:
        raise ValueError("Backup file size is outside the supported bound.")
    validate_backup_file(source)
    write_frame(port, Frame(FrameType.RESTORE_BEGIN, 0, struct.pack(">I", size)))
    require_ack(port, 0)
    sent = 0
    sequence = 1
    with source.open("rb") as backup:
        while sent < size:
            chunk = backup.read(min(_DATA_BYTES, size - sent))
            if not chunk:
                raise OSError("Backup file changed or was truncated during transfer.")
            write_frame(port, Frame(FrameType.RESTORE_DATA, sequence, chunk))
            require_ack(port, sequence)
            sent += len(chunk)
            sequence += 1
    write_frame(port, Frame(FrameType.RESTORE_COMMIT, sequence))
    require_ack(port, sequence)
    return sent


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="AMIR BOOT HUB USB serial backup client (requires matching device firmware protocol).")
    parser.add_argument("--port", required=True, help="USB serial port, e.g. COM5 or /dev/ttyACM0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--timeout", type=float, default=10.0)
    commands = parser.add_subparsers(dest="command", required=True)
    download = commands.add_parser("backup")
    download.add_argument("--project-id", required=True)
    download.add_argument("--output", type=Path, required=True)
    restore = commands.add_parser("restore")
    restore.add_argument("--input", type=Path, required=True)
    args = parser.parse_args(argv)
    if args.baud < 9600 or args.timeout <= 0:
        parser.error("baud must be >= 9600 and timeout must be positive")
    try:
        with _serial(args.port, args.baud, args.timeout) as port:
            if args.command == "backup":
                count = download_backup(port, args.project_id, args.output)
                print(f"Backup received: {count} bytes -> {args.output}")
            else:
                count = upload_backup(port, args.input)
                print(f"Backup restored: {count} bytes. Device acknowledged the durable catalog-verified install.")
    except (OSError, RuntimeError, ValueError, UsbProtocolError, TimeoutError) as exc:
        print(f"USB backup failed: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
