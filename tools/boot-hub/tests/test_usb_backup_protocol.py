import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from usb_backup_protocol import (
    Frame, FrameType, MAX_PAYLOAD, UsbProtocolError,
    decode_frame, encode_frame, read_frame, write_frame,
)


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


if __name__ == "__main__":
    unittest.main()
