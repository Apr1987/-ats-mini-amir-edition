import hashlib
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from usb_backup_protocol import (
    Frame, FrameType, MAX_PAYLOAD, UsbProtocolError,
    decode_frame, encode_frame, read_frame, write_frame,
)
from usb_backup_client import download_backup, upload_backup, validate_backup_file


def make_backup(image=b"ABCD"):
    header = {
        "schema": 1,
        "project_id": "radio",
        "version": "1.0",
        "board_variant": "ospi",
        "image_size_bytes": len(image),
        "sha256": hashlib.sha256(image).hexdigest(),
        "image_format": "esp32-app-v1",
        "minimum_manager_protocol": 1,
    }
    encoded = json.dumps(header, sort_keys=True, separators=(",", ":")).encode()
    return b"AMIRBKP1" + struct.pack(">I", len(encoded)) + encoded + image


class FakeSerial:
    def __init__(self, incoming=b""):
        self.incoming = bytearray(incoming)
        self.outgoing = bytearray()

    def read(self, count):
        result = bytes(self.incoming[:count])
        del self.incoming[:count]
        return result

    def write(self, data):
        self.outgoing.extend(data)
        return len(data)

    def flush(self):
        pass


class FragmentedSerial(FakeSerial):
    def __init__(self, incoming=b"", max_read=3, max_write=None):
        super().__init__(incoming)
        self.max_read = max_read
        self.max_write = max_write

    def read(self, count):
        return super().read(min(count, self.max_read))

    def write(self, data):
        if self.max_write is not None:
            data = data[:self.max_write]
        self.outgoing.extend(data)
        return len(data)


class UsbBackupProtocolTests(unittest.TestCase):
    def test_round_trip_empty_and_maximum_payload(self):
        for frame in (
            Frame(FrameType.ACK, 0),
            Frame(FrameType.BACKUP_DATA, 0xFFFFFFFF, b"x" * MAX_PAYLOAD),
        ):
            with self.subTest(size=len(frame.payload)):
                self.assertEqual(decode_frame(encode_frame(frame)), frame)

    def test_rejects_bad_crc(self):
        encoded = bytearray(encode_frame(Frame(FrameType.ACK, 7)))
        encoded[-1] ^= 0x80
        with self.assertRaisesRegex(UsbProtocolError, "CRC"):
            decode_frame(bytes(encoded))

    def test_rejects_trailing_or_truncated_bytes(self):
        encoded = encode_frame(Frame(FrameType.ACK, 1))
        with self.assertRaises(UsbProtocolError):
            decode_frame(encoded[:-1])
        with self.assertRaises(UsbProtocolError):
            decode_frame(encoded + b"x")

    def test_rejects_oversized_payload_before_reading_body(self):
        header = b"ABHU" + bytes((1, FrameType.ACK)) + (1).to_bytes(4, "big") + (1025).to_bytes(4, "big")
        with self.assertRaisesRegex(UsbProtocolError, "header"):
            read_frame(FakeSerial(header))

    def test_stream_read_and_write(self):
        expected = Frame(FrameType.BACKUP_DATA, 3, b"radio")
        incoming = FakeSerial(encode_frame(expected))
        self.assertEqual(read_frame(incoming), expected)
        outgoing = FakeSerial()
        write_frame(outgoing, expected)
        self.assertEqual(bytes(outgoing.outgoing), encode_frame(expected))

    def test_read_frame_handles_fragmented_serial_reads(self):
        expected = Frame(FrameType.BACKUP_DATA, 3, b"fragmented transport")
        incoming = FragmentedSerial(encode_frame(expected), max_read=2)
        self.assertEqual(read_frame(incoming), expected)

    def test_write_frame_rejects_short_serial_write(self):
        outgoing = FragmentedSerial(max_write=4)
        with self.assertRaisesRegex(UsbProtocolError, "incomplete"):
            write_frame(outgoing, Frame(FrameType.ACK, 1))


class UsbBackupClientTests(unittest.TestCase):
    def test_download_writes_validated_envelope_and_acknowledges_chunks(self):
        payload = make_backup(b"ABCD" * 300)
        incoming = encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", len(payload))))
        for sequence, start in enumerate(range(0, len(payload), 1024), 1):
            incoming += encode_frame(Frame(FrameType.BACKUP_DATA, sequence, payload[start:start + 1024]))
        chunk_count = (len(payload) + 1023) // 1024
        incoming += encode_frame(Frame(FrameType.BACKUP_END, chunk_count + 1))
        port = FakeSerial(incoming)
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            count = download_backup(port, "radio", destination)
            self.assertEqual(count, len(payload))
            self.assertEqual(destination.read_bytes(), payload)
            self.assertEqual(validate_backup_file(destination), len(payload))
            sent = bytes(port.outgoing)
            first_len = len(encode_frame(Frame(FrameType.GET_BACKUP, 0, b"radio")))
            self.assertEqual(decode_frame(sent[:first_len]), Frame(FrameType.GET_BACKUP, 0, b"radio"))
            offset = first_len
            for sequence in range(1, chunk_count + 1):
                ack = decode_frame(sent[offset:offset + 18])
                self.assertEqual(ack, Frame(FrameType.ACK, sequence))
                offset += 18

    def test_download_rejects_backup_for_different_project(self):
        payload = make_backup(b"ABCD")
        header_size = struct.unpack(">I", payload[8:12])[0]
        header = json.loads(payload[12:12 + header_size])
        header["project_id"] = "other-radio"
        encoded = json.dumps(header, sort_keys=True, separators=(",", ":")).encode()
        payload = b"AMIRBKP1" + struct.pack(">I", len(encoded)) + encoded + payload[12 + header_size:]
        incoming = encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", len(payload))))
        for sequence, start in enumerate(range(0, len(payload), 1024), 1):
            incoming += encode_frame(Frame(FrameType.BACKUP_DATA, sequence, payload[start:start + 1024]))
        chunk_count = (len(payload) + 1023) // 1024
        incoming += encode_frame(Frame(FrameType.BACKUP_END, chunk_count + 1))
        port = FakeSerial(incoming)
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            with self.assertRaisesRegex(ValueError, "does not match"):
                download_backup(port, "radio", destination)
            self.assertFalse(destination.exists())
            self.assertEqual(list(Path(temporary).iterdir()), [])

    def test_download_reports_device_error_before_backup_info(self):
        port = FakeSerial(encode_frame(Frame(FrameType.ERROR, 0, b"backup unavailable")))
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            with self.assertRaisesRegex(UsbProtocolError, "backup unavailable"):
                download_backup(port, "radio", destination)
            self.assertFalse(destination.exists())
            self.assertEqual(list(Path(temporary).iterdir()), [])

    def test_download_reports_device_error_midstream_and_removes_partial_file(self):
        payload = make_backup(b"ABCD")
        incoming = encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", len(payload))))
        incoming += encode_frame(Frame(FrameType.ERROR, 1, b"flash read failed"))
        port = FakeSerial(incoming)
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            with self.assertRaisesRegex(UsbProtocolError, "flash read failed"):
                download_backup(port, "radio", destination)
            self.assertFalse(destination.exists())
            self.assertEqual(list(Path(temporary).iterdir()), [])

    def test_download_timeout_does_not_leave_partial_file(self):
        port = FakeSerial(encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", 8))))
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            with self.assertRaises(TimeoutError):
                download_backup(port, "radio", destination)
            self.assertFalse(destination.exists())
            self.assertEqual(list(Path(temporary).iterdir()), [])

    def test_download_never_overwrites_existing_backup(self):
        payload = make_backup(b"ABCD")
        incoming = encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", len(payload))))
        for sequence, start in enumerate(range(0, len(payload), 1024), 1):
            incoming += encode_frame(Frame(FrameType.BACKUP_DATA, sequence, payload[start:start + 1024]))
        chunk_count = (len(payload) + 1023) // 1024
        incoming += encode_frame(Frame(FrameType.BACKUP_END, chunk_count + 1))
        port = FakeSerial(incoming)
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            destination.write_bytes(b"keep existing")
            with self.assertRaises(FileExistsError):
                download_backup(port, "radio", destination)
            self.assertEqual(destination.read_bytes(), b"keep existing")
            self.assertEqual([item.name for item in Path(temporary).iterdir()], ["radio.amirbkp"])

    def test_restore_sends_bounded_chunks_and_waits_for_each_ack(self):
        payload = make_backup(b"Z" * 1300)
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "radio.amirbkp"
            source.write_bytes(payload)
            chunk_count = (len(payload) + 1023) // 1024
            incoming = b"".join(
                encode_frame(Frame(FrameType.ACK, sequence))
                for sequence in range(chunk_count + 2)
            )
            port = FakeSerial(incoming)
            self.assertEqual(upload_backup(port, source), len(payload))
            encoded = bytes(port.outgoing)
            frames = []
            offset = 0
            while offset < len(encoded):
                payload_len = int.from_bytes(encoded[offset + 10:offset + 14], "big")
                frame_len = 14 + payload_len + 4
                frames.append(decode_frame(encoded[offset:offset + frame_len]))
                offset += frame_len
            self.assertEqual([frame.kind for frame in frames], [
                FrameType.RESTORE_BEGIN,
                *([FrameType.RESTORE_DATA] * chunk_count),
                FrameType.RESTORE_COMMIT,
            ])
            self.assertEqual(frames[0].payload, struct.pack(">I", len(payload)))
            self.assertEqual(b"".join(frame.payload for frame in frames[1:-1]), payload)

    def test_restore_rejects_bad_envelope_before_serial_write(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "bad.amirbkp"
            malformed = bytearray(make_backup(b"ABCD"))
            malformed[-1] ^= 0x01
            source.write_bytes(malformed)
            port = FakeSerial()
            with self.assertRaisesRegex(ValueError, "digest"):
                upload_backup(port, source)
            self.assertEqual(port.outgoing, b"")

    def test_validate_rejects_unhashable_board_variant_as_clean_value_error(self):
        payload = make_backup(b"ABCD")
        header_size = struct.unpack(">I", payload[8:12])[0]
        header = json.loads(payload[12:12 + header_size])
        header["board_variant"] = ["ospi"]
        encoded = json.dumps(header, separators=(",", ":")).encode()
        malformed = b"AMIRBKP1" + struct.pack(">I", len(encoded)) + encoded + b"ABCD"
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "malformed.amirbkp"
            source.write_bytes(malformed)
            with self.assertRaisesRegex(ValueError, "metadata values"):
                validate_backup_file(source)

    def test_validate_rejects_version_characters_firmware_cannot_accept(self):
        for version in ("../1.0", "1.0/evil", "version with spaces", ""):
            with self.subTest(version=version):
                payload = make_backup(b"ABCD")
                header_size = struct.unpack(">I", payload[8:12])[0]
                header = json.loads(payload[12:12 + header_size])
                header["version"] = version
                encoded = json.dumps(header, separators=(",", ":")).encode()
                malformed = b"AMIRBKP1" + struct.pack(">I", len(encoded)) + encoded + b"ABCD"
                with tempfile.TemporaryDirectory() as temporary:
                    source = Path(temporary) / "invalid-version.amirbkp"
                    source.write_bytes(malformed)
                    with self.assertRaisesRegex(ValueError, "metadata values"):
                        validate_backup_file(source)

    def test_validate_rejects_manager_protocol_newer_than_firmware(self):
        payload = make_backup(b"ABCD")
        header_size = struct.unpack(">I", payload[8:12])[0]
        header = json.loads(payload[12:12 + header_size])
        header["minimum_manager_protocol"] = 2
        encoded = json.dumps(header, separators=(",", ":")).encode()
        malformed = b"AMIRBKP1" + struct.pack(">I", len(encoded)) + encoded + b"ABCD"
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "future-protocol.amirbkp"
            source.write_bytes(malformed)
            with self.assertRaisesRegex(ValueError, "metadata values"):
                validate_backup_file(source)

    def test_restore_refuses_oversized_file_before_serial_write(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "oversized.amirbkp"
            source.write_bytes(b"x" * (6 * 1024 * 1024 + 4096 + 13))
            port = FakeSerial()
            with self.assertRaisesRegex(ValueError, "supported bound"):
                upload_backup(port, source)
            self.assertEqual(port.outgoing, b"")


    def test_restore_stops_on_ack_sequence_mismatch_before_sending_more_data(self):
        payload = make_backup(b"ABCD")
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "radio.amirbkp"
            source.write_bytes(payload)
            port = FakeSerial(encode_frame(Frame(FrameType.ACK, 99)))
            with self.assertRaisesRegex(UsbProtocolError, "does not match"):
                upload_backup(port, source)
            encoded = bytes(port.outgoing)
            first = decode_frame(encoded)
            self.assertEqual(first.kind, FrameType.RESTORE_BEGIN)
            self.assertEqual(len(encoded), len(encode_frame(first)))

    def test_restore_stops_after_disconnect_before_sending_next_chunk(self):
        payload = make_backup(b"Z" * 1300)
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "radio.amirbkp"
            source.write_bytes(payload)
            # Device accepts RESTORE_BEGIN but disconnects before acknowledging it.
            port = FakeSerial()
            with self.assertRaises(TimeoutError):
                upload_backup(port, source)
            first = decode_frame(bytes(port.outgoing))
            self.assertEqual(first.kind, FrameType.RESTORE_BEGIN)
            self.assertEqual(len(port.outgoing), len(encode_frame(first)))

    def test_restore_stops_on_device_error_ack(self):
        payload = make_backup(b"ABCD")
        device_error = encode_frame(Frame(FrameType.ERROR, 0, b"catalog rejected"))
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "radio.amirbkp"
            source.write_bytes(payload)
            port = FakeSerial(device_error)
            with self.assertRaisesRegex(UsbProtocolError, "catalog rejected"):
                upload_backup(port, source)
            first = decode_frame(bytes(port.outgoing))
            self.assertEqual(first.kind, FrameType.RESTORE_BEGIN)
            self.assertEqual(len(port.outgoing), len(encode_frame(first)))


if __name__ == "__main__":
    unittest.main()
