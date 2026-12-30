from __future__ import annotations

import tempfile
import hashlib
import unittest
import sys
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import radio_rescue


FLASH_BYTES = radio_rescue.FLASH_BYTES
FLASH_ID = "Detected flash size: 16MB"
DEVICE_MAC = "11:22:33:44:55:66"
DIAGNOSTIC = f"{FLASH_ID}\nMAC: {DEVICE_MAC}"


def write_erased_image(path: Path) -> None:
    block = b"\xff" * (1024 * 1024)
    with path.open("wb") as stream:
        for _ in range(16):
            stream.write(block)


class RadioRescueTests(unittest.TestCase):
    def test_backup_manifest_and_full_image_verify(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"

            def fake_run(port, baud, *args):
                self.assertEqual(args[0], "read-flash")
                write_erased_image(Path(args[3]))
                return "read complete"

            with patch.object(radio_rescue, "diagnose", return_value=DIAGNOSTIC), patch.object(
                radio_rescue, "_run_esptool", side_effect=fake_run
            ):
                manifest = radio_rescue.create_full_backup("COM3", image)

            self.assertEqual(image.stat().st_size, FLASH_BYTES)
            self.assertEqual(manifest["flash_bytes"], FLASH_BYTES)
            self.assertEqual(radio_rescue.verify_full_backup(image)["sha256"], manifest["sha256"])

    def test_backup_refuses_overwrite_before_device_access(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            image.write_bytes(b"keep")
            with patch.object(radio_rescue, "diagnose") as diagnose:
                with self.assertRaises(radio_rescue.RescueError):
                    radio_rescue.create_full_backup("COM3", image)
                diagnose.assert_not_called()
            self.assertEqual(image.read_bytes(), b"keep")

    def test_verify_rejects_modified_backup(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            with patch.object(radio_rescue, "diagnose", return_value=DIAGNOSTIC), patch.object(
                radio_rescue, "_run_esptool",
                side_effect=lambda port, baud, *args: (write_erased_image(Path(args[3])) or "read complete"),
            ):
                radio_rescue.create_full_backup("COM3", image)
            with image.open("r+b") as stream:
                stream.seek(1234)
                stream.write(b"\x00")
            with self.assertRaisesRegex(radio_rescue.RescueError, "SHA-256 mismatch"):
                radio_rescue.verify_full_backup(image)

    def test_restore_requires_explicit_confirmation(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            manifest = {
                "format": radio_rescue.FORMAT,
                "schema": radio_rescue.SCHEMA,
                "chip": radio_rescue.CHIP,
                "flash_bytes": FLASH_BYTES,
                "created_utc": "2026-12-29T00:00:00+00:00",
                "image_file": image.name,
                "sha256": radio_rescue._sha256(image),
                "chip_mac": DEVICE_MAC,
                "flash_id_diagnostic": FLASH_ID,
                "read_command_output": "test fixture",
            }
            radio_rescue._manifest_path(image).write_text(__import__("json").dumps(manifest))
            with patch.object(radio_rescue, "_run_esptool") as run:
                with self.assertRaisesRegex(radio_rescue.RescueError, "explicit confirmation"):
                    radio_rescue.restore_full_flash("COM3", image)
                run.assert_not_called()

    def test_restore_checks_capacity_before_writing(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            manifest = {
                "format": radio_rescue.FORMAT, "schema": radio_rescue.SCHEMA,
                "chip": radio_rescue.CHIP, "flash_bytes": FLASH_BYTES,
                "created_utc": "2026-12-29T00:00:00+00:00", "image_file": image.name,
                "sha256": radio_rescue._sha256(image), "chip_mac": DEVICE_MAC, "flash_id_diagnostic": FLASH_ID,
                "read_command_output": "fixture",
            }
            radio_rescue._manifest_path(image).write_text(__import__("json").dumps(manifest))
            with patch.object(radio_rescue, "diagnose", return_value="Detected flash size: 8MB"), patch.object(
                radio_rescue, "_run_esptool"
            ) as run:
                with self.assertRaisesRegex(radio_rescue.RescueError, "capacity"):
                    radio_rescue.restore_full_flash("COM3", image, confirmed=True)
                run.assert_not_called()

    def test_backup_rejects_short_flash_read_without_publishing(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"

            def short_read(port, baud, *args):
                Path(args[3]).write_bytes(b"\xff" * 4096)
                return "short read fixture"

            with patch.object(radio_rescue, "diagnose", return_value=DIAGNOSTIC), patch.object(
                radio_rescue, "_run_esptool", side_effect=short_read
            ):
                with self.assertRaisesRegex(radio_rescue.RescueError, "expected exactly"):
                    radio_rescue.create_full_backup("COM3", image)

            self.assertFalse(image.exists())
            self.assertFalse(radio_rescue._manifest_path(image).exists())

    def test_backup_does_not_publish_partial_image_when_usb_disconnects(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"

            def disconnected(port, baud, *args):
                Path(args[3]).write_bytes(b"partial read")
                raise radio_rescue.RescueError(
                    "esptool failed with exit code 2.\\nserial port disconnected"
                )

            with patch.object(radio_rescue, "diagnose", return_value=DIAGNOSTIC), patch.object(
                radio_rescue, "_run_esptool", side_effect=disconnected
            ):
                with self.assertRaisesRegex(radio_rescue.RescueError, "serial port disconnected"):
                    radio_rescue.create_full_backup("COM3", image)

            self.assertFalse(image.exists())
            self.assertFalse(radio_rescue._manifest_path(image).exists())
            self.assertEqual(list(Path(directory).iterdir()), [])

    def test_backup_rolls_back_image_if_manifest_publish_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            real_publish = radio_rescue._atomic_publish
            publish_calls = 0

            def fail_manifest(temp_path, destination):
                nonlocal publish_calls
                publish_calls += 1
                if publish_calls == 2:
                    raise OSError("simulated manifest publication failure")
                real_publish(temp_path, destination)

            def fake_read(port, baud, *args):
                write_erased_image(Path(args[3]))
                return "read complete"

            with patch.object(radio_rescue, "diagnose", return_value=DIAGNOSTIC), patch.object(
                radio_rescue, "_run_esptool", side_effect=fake_read
            ), patch.object(radio_rescue, "_atomic_publish", side_effect=fail_manifest):
                with self.assertRaisesRegex(OSError, "manifest publication failure"):
                    radio_rescue.create_full_backup("COM3", image)

            self.assertEqual(publish_calls, 2)
            self.assertFalse(image.exists())
            self.assertFalse(radio_rescue._manifest_path(image).exists())

    def test_restore_writes_only_after_matching_device_and_confirmation(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            manifest = {
                "format": radio_rescue.FORMAT,
                "schema": radio_rescue.SCHEMA,
                "chip": radio_rescue.CHIP,
                "flash_bytes": FLASH_BYTES,
                "chip_mac": DEVICE_MAC,
                "created_utc": "2026-12-29T00:00:00+00:00",
                "image_file": image.name,
                "sha256": radio_rescue._sha256(image),
                "flash_id_diagnostic": DIAGNOSTIC,
                "read_command_output": "test fixture",
            }
            radio_rescue._manifest_path(image).write_text(__import__("json").dumps(manifest))
            with patch.object(radio_rescue, "diagnose", return_value=DIAGNOSTIC), patch.object(
                radio_rescue, "_run_esptool", return_value="write complete"
            ) as run:
                result = radio_rescue.restore_full_flash(
                    "COM3", image, baud=921600, confirmed=True
                )
            self.assertEqual(result, "write complete")
            run.assert_called_once_with(
                "COM3", 921600, "write-flash", "--flash-size", "16MB", "0x0",
                str(image.resolve()),
            )

    def test_restore_refuses_different_device_mac_before_write(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            manifest = {
                "format": radio_rescue.FORMAT,
                "schema": radio_rescue.SCHEMA,
                "chip": radio_rescue.CHIP,
                "flash_bytes": FLASH_BYTES,
                "chip_mac": DEVICE_MAC,
                "created_utc": "2026-12-29T00:00:00+00:00",
                "image_file": image.name,
                "sha256": radio_rescue._sha256(image),
                "flash_id_diagnostic": DIAGNOSTIC,
                "read_command_output": "test fixture",
            }
            radio_rescue._manifest_path(image).write_text(__import__("json").dumps(manifest))
            other_device = f"{FLASH_ID}\nMAC: AA:BB:CC:DD:EE:FF"
            with patch.object(radio_rescue, "diagnose", return_value=other_device), patch.object(
                radio_rescue, "_run_esptool"
            ) as run:
                with self.assertRaisesRegex(radio_rescue.RescueError, "MAC does not match"):
                    radio_rescue.restore_full_flash("COM3", image, confirmed=True)
                run.assert_not_called()

    def test_verify_rejects_oversized_manifest_before_json_parse(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            radio_rescue._manifest_path(image).write_text(" " * (radio_rescue._MAX_MANIFEST_BYTES + 1))
            with self.assertRaisesRegex(radio_rescue.RescueError, "16 KiB"):
                radio_rescue.verify_full_backup(image)

    def test_verify_rejects_untrusted_or_unbounded_manifest_metadata(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            manifest = {
                "format": radio_rescue.FORMAT,
                "schema": radio_rescue.SCHEMA,
                "chip": radio_rescue.CHIP,
                "flash_bytes": FLASH_BYTES,
                "created_utc": "not-a-timestamp",
                "image_file": image.name,
                "sha256": radio_rescue._sha256(image),
                "chip_mac": DEVICE_MAC,
                "flash_id_diagnostic": FLASH_ID,
                "read_command_output": "fixture",
            }
            radio_rescue._manifest_path(image).write_text(__import__("json").dumps(manifest))
            with self.assertRaisesRegex(radio_rescue.RescueError, "timestamp is invalid"):
                radio_rescue.verify_full_backup(image)

    def test_partition_table_inspection_reports_valid_entries(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            entry = (
                b"\xaa\x50" + bytes([1, 2]) +
                (0x9000).to_bytes(4, "little") +
                (0x5000).to_bytes(4, "little") +
                b"nvs" + b"\0" * 13 + (0).to_bytes(4, "little")
            )
            with image.open("r+b") as stream:
                stream.seek(0x8000)
                stream.write(entry)
            entries = radio_rescue.inspect_partition_table(image)
            self.assertEqual(len(entries), 1)
            self.assertEqual(entries[0]["label"], "nvs")
            self.assertEqual(entries[0]["offset"], 0x9000)
            self.assertEqual(entries[0]["end"], 0xE000)

    def test_partition_table_inspection_rejects_overlap(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            def make_entry(label, offset, size):
                return (
                    b"\xaa\x50" + bytes([1, 2]) +
                    offset.to_bytes(4, "little") + size.to_bytes(4, "little") +
                    label.encode("ascii") + b"\0" * (16 - len(label)) +
                    (0).to_bytes(4, "little")
                )
            with image.open("r+b") as stream:
                stream.seek(0x8000)
                stream.write(make_entry("first", 0x9000, 0x4000))
                stream.write(make_entry("second", 0xB000, 0x4000))
            with self.assertRaisesRegex(radio_rescue.RescueError, "overlap"):
                radio_rescue.inspect_partition_table(image)

    def test_partition_table_inspection_verifies_optional_md5(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            entry = (
                b"\xaa\x50" + bytes([1, 2]) +
                (0x9000).to_bytes(4, "little") +
                (0x5000).to_bytes(4, "little") +
                b"nvs" + b"\0" * 13 + (0).to_bytes(4, "little")
            )
            marker = b"\xeb\xeb" + hashlib.md5(entry, usedforsecurity=False).digest() + b"\xff" * 14
            with image.open("r+b") as stream:
                stream.seek(0x8000)
                stream.write(entry + marker)
            self.assertEqual(radio_rescue.inspect_partition_table(image)[0]["label"], "nvs")

    def test_partition_table_inspection_rejects_bad_md5(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            entry = (
                b"\xaa\x50" + bytes([1, 2]) +
                (0x9000).to_bytes(4, "little") +
                (0x5000).to_bytes(4, "little") +
                b"nvs" + b"\0" * 13 + (0).to_bytes(4, "little")
            )
            marker = b"\xeb\xeb" + b"\0" * 16 + b"\xff" * 14
            with image.open("r+b") as stream:
                stream.seek(0x8000)
                stream.write(entry + marker)
            with self.assertRaisesRegex(radio_rescue.RescueError, "MD5 checksum mismatch"):
                radio_rescue.inspect_partition_table(image)

    def test_partition_table_inspection_rejects_bad_magic(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "radio.bin"
            write_erased_image(image)
            with image.open("r+b") as stream:
                stream.seek(0x8000)
                stream.write(b"\x00\x00" + b"\0" * 30)
            with self.assertRaisesRegex(radio_rescue.RescueError, "Invalid partition-table entry magic"):
                radio_rescue.inspect_partition_table(image)

    def test_install_is_fail_closed(self):
        with patch.object(radio_rescue, "diagnose") as diagnose:
            self.assertEqual(radio_rescue.main(["install-boot-hub"]), 2)
            diagnose.assert_not_called()


    def test_esptool_timeout_reports_usb_or_power_check(self):
        with patch.object(radio_rescue.subprocess, "run",
                          side_effect=radio_rescue.subprocess.TimeoutExpired(["esptool"], 900)):
            with self.assertRaisesRegex(radio_rescue.RescueError, "timed out.*USB cable and radio power"):
                radio_rescue._run_esptool("COM3", 460800, "flash-id")

    def test_esptool_missing_executable_has_actionable_error(self):
        with patch.object(radio_rescue.subprocess, "run",
                          side_effect=FileNotFoundError("missing")):
            with self.assertRaisesRegex(radio_rescue.RescueError, "Required rescue executable was not found"):
                radio_rescue._run_esptool("COM3", 460800, "flash-id")

    def test_esptool_nonzero_exit_preserves_diagnostic_output(self):
        completed = type("Completed", (), {"returncode": 2, "stdout": "serial port disconnected"})()
        with patch.object(radio_rescue.subprocess, "run", return_value=completed):
            with self.assertRaisesRegex(radio_rescue.RescueError, "serial port disconnected"):
                radio_rescue._run_esptool("COM3", 460800, "read-flash", "0", "16", "image.bin")


if __name__ == "__main__":
    unittest.main()
