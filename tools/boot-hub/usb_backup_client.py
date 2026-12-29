from __future__ import annotations

import argparse
import os
from pathlib import Path
import struct
import sys
import tempfile

from usb_backup_protocol import (
    Frame, FrameType, MAX_BACKUP_BYTES, MAX_PAYLOAD,
    UsbProtocolError, read_frame, write_frame, require_ack,
)

_DATA_BYTES = MAX_PAYLOAD


def _serial(port_name: str, baud: int, timeout: float):
    try:
        import serial
    except ImportError as exc:
        raise RuntimeError("Install pyserial with: python -m pip install pyserial") from exc
    return serial.Serial(port=port_name, baudrate=baud, timeout=timeout, write_timeout=timeout)


def download_backup(port, project_id: str, destination: Path) -> int:
    encoded_id = project_id.encode("ascii", errors="strict")
    if not 2 <= len(encoded_id) <= 31 or any(
        not (b in b"abcdefghijklmnopqrstuvwxyz0123456789-") for b in encoded_id
    ):
        raise ValueError("Project ID must be 2-31 lowercase ASCII letters, digits or hyphens.")
    write_frame(port, Frame(FrameType.GET_BACKUP, 0, encoded_id))
    info = read_frame(port)
    if info.kind != FrameType.BACKUP_INFO or info.sequence != 0 or len(info.payload) != 4:
        raise UsbProtocolError("Device did not return a valid backup size.")
    total = struct.unpack(">I", info.payload)[0]
    if not 1 <= total <= MAX_BACKUP_BYTES:
        raise UsbProtocolError("Device backup size is outside the supported bound.")

    destination = destination.expanduser().resolve()
    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary_name = tempfile.mkstemp(prefix=".amir-backup-", dir=destination.parent)
    received = 0
    sequence = 1
    try:
        with os.fdopen(fd, "wb") as output:
            while received < total:
                frame = read_frame(port)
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
            if end.kind != FrameType.BACKUP_END or end.sequence != sequence:
                raise UsbProtocolError("Device did not terminate the backup stream correctly.")
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary_name, destination)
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
                print(f"Backup sent: {count} bytes. Device-side authentication and restore result acknowledged.")
    except (OSError, RuntimeError, ValueError, UsbProtocolError, TimeoutError) as exc:
        print(f"USB backup failed: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
