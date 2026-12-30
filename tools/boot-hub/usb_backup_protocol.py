from __future__ import annotations

import struct
import zlib
from dataclasses import dataclass

MAGIC = b"ABHU"
VERSION = 1
MAX_PAYLOAD = 1024
_HEADER = struct.Struct(">4sBBII")
_CRC = struct.Struct(">I")
MAX_BACKUP_BYTES = 6 * 1024 * 1024 + 4096 + 12


class UsbProtocolError(ValueError):
    pass


class FrameType:
    GET_BACKUP = 1
    BACKUP_INFO = 2
    BACKUP_DATA = 3
    BACKUP_END = 4
    RESTORE_BEGIN = 5
    RESTORE_DATA = 6
    RESTORE_COMMIT = 7
    ACK = 8
    ERROR = 9


@dataclass(frozen=True)
class Frame:
    kind: int
    sequence: int
    payload: bytes = b""


def encode_frame(frame: Frame) -> bytes:
    if type(frame.kind) is not int or not 1 <= frame.kind <= 255:
        raise UsbProtocolError("Frame type is outside the wire range.")
    if type(frame.sequence) is not int or not 0 <= frame.sequence <= 0xFFFFFFFF:
        raise UsbProtocolError("Frame sequence is outside the wire range.")
    if not isinstance(frame.payload, bytes) or len(frame.payload) > MAX_PAYLOAD:
        raise UsbProtocolError("Frame payload is not bytes or exceeds the 1024-byte limit.")
    header = _HEADER.pack(MAGIC, VERSION, frame.kind, frame.sequence, len(frame.payload))
    body = header + frame.payload
    return body + _CRC.pack(zlib.crc32(body) & 0xFFFFFFFF)


def decode_frame(data: bytes) -> Frame:
    if not isinstance(data, bytes) or len(data) < _HEADER.size + _CRC.size:
        raise UsbProtocolError("USB frame is truncated.")
    magic, version, kind, sequence, payload_size = _HEADER.unpack(data[:_HEADER.size])
    if magic != MAGIC or version != VERSION:
        raise UsbProtocolError("USB frame magic or protocol version is unsupported.")
    if payload_size > MAX_PAYLOAD or len(data) != _HEADER.size + payload_size + _CRC.size:
        raise UsbProtocolError("USB frame length is invalid.")
    expected_crc = _CRC.unpack(data[-_CRC.size:])[0]
    if (zlib.crc32(data[:-_CRC.size]) & 0xFFFFFFFF) != expected_crc:
        raise UsbProtocolError("USB frame CRC mismatch.")
    return Frame(kind, sequence, data[_HEADER.size:-_CRC.size])


def read_exact(port, count: int) -> bytes:
    if count < 0:
        raise UsbProtocolError("Negative read length.")
    chunks = bytearray()
    while len(chunks) < count:
        part = port.read(count - len(chunks))
        if not part:
            raise TimeoutError("USB serial transfer timed out.")
        chunks.extend(part)
    return bytes(chunks)


def read_frame(port) -> Frame:
    header = read_exact(port, _HEADER.size)
    magic, version, kind, sequence, payload_size = _HEADER.unpack(header)
    if magic != MAGIC or version != VERSION or payload_size > MAX_PAYLOAD:
        raise UsbProtocolError("USB frame header is invalid.")
    payload = read_exact(port, payload_size)
    checksum = read_exact(port, _CRC.size)
    return decode_frame(header + payload + checksum)


def write_frame(port, frame: Frame) -> None:
    encoded = encode_frame(frame)
    written = port.write(encoded)
    if written is not None and written != len(encoded):
        raise UsbProtocolError("USB serial write was incomplete.")
    if hasattr(port, "flush"):
        port.flush()


def require_ack(port, sequence: int) -> None:
    reply = read_frame(port)
    if reply.kind == FrameType.ERROR:
        raise UsbProtocolError(reply.payload.decode("utf-8", errors="replace")[:200])
    if reply.kind != FrameType.ACK or reply.sequence != sequence:
        raise UsbProtocolError("Device acknowledgement does not match the outstanding frame.")
