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
from usb_backup_client import download_backup, upload_backup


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


class UsbBackupClientTests(unittest.TestCase):
    def test_download_writes_atomically_and_acknowledges_chunks(self):
        image = b"ABCD" * 300
        chunks = [image[:1024], image[1024:]]
        incoming = encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", len(image))))
        for sequence, chunk in enumerate(chunks, 1):
            incoming += encode_frame(Frame(FrameType.BACKUP_DATA, sequence, chunk))
        incoming += encode_frame(Frame(FrameType.BACKUP_END, len(chunks) + 1))
        port = FakeSerial(incoming)
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            count = download_backup(port, "radio", destination)
            self.assertEqual(count, len(image))
            self.assertEqual(destination.read_bytes(), image)
            sent = bytes(port.outgoing)
            first_len = len(encode_frame(Frame(FrameType.GET_BACKUP, 0, b"radio")))
            self.assertEqual(decode_frame(sent[:first_len]), Frame(FrameType.GET_BACKUP, 0, b"radio"))
            offset = first_len
            for sequence in (1, 2):
                ack = decode_frame(sent[offset:offset + 18])
                self.assertEqual(ack, Frame(FrameType.ACK, sequence))
                offset += 18

    def test_download_timeout_does_not_leave_partial_file(self):
        port = FakeSerial(encode_frame(Frame(FrameType.BACKUP_INFO, 0, struct.pack(">I", 8))))
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "radio.amirbkp"
            with self.assertRaises(TimeoutError):
                download_backup(port, "radio", destination)
            self.assertFalse(destination.exists())
            self.assertEqual(list(Path(temporary).iterdir()), [])

    def test_restore_sends_bounded_chunks_and_waits_for_each_ack(self):
        payload = b"Z" * 1300
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "radio.amirbkp"
            source.write_bytes(payload)
            incoming = b"".join(
                encode_frame(Frame(FrameType.ACK, sequence))
                for sequence in (0, 1, 2, 3)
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
                FrameType.RESTORE_BEGIN, FrameType.RESTORE_DATA,
                FrameType.RESTORE_DATA, FrameType.RESTORE_COMMIT,
            ])
            self.assertEqual(frames[0].payload, struct.pack(">I", len(payload)))
            self.assertEqual(frames[1].payload + frames[2].payload, payload)

    def test_restore_refuses_oversized_file_before_serial_write(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "oversized.amirbkp"
            source.write_bytes(b"x" * (6 * 1024 * 1024 + 4096 + 13))
            port = FakeSerial()
            with self.assertRaisesRegex(ValueError, "supported bound"):
                upload_backup(port, source)
            self.assertEqual(port.outgoing, b"")


if __name__ == "__main__":
    unittest.main()
