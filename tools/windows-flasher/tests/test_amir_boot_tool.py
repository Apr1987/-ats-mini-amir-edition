import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import amir_boot_tool as tool


class WindowsFlasherTests(unittest.TestCase):
    def test_parse_flash_size_units(self):
        self.assertEqual(tool.parse_flash_size("Detected flash size: 16 MB"), 16 * 1024 * 1024)
        self.assertEqual(tool.parse_flash_size("Detected flash size: 8192 KB"), 8 * 1024 * 1024)
        self.assertEqual(tool.parse_flash_size("Detected flash size: 4096 B"), 4096)

    def test_parse_flash_size_rejects_unknown_output(self):
        with self.assertRaisesRegex(tool.ToolError, "Could not determine flash capacity"):
            tool.parse_flash_size("Flash ID: unknown")

    def test_parse_mac_normalizes_case(self):
        self.assertEqual(tool.parse_mac("MAC: AA:bb:01:02:03:FF"), "aa:bb:01:02:03:ff")

    def test_parse_mac_rejects_invalid_output(self):
        with self.assertRaisesRegex(tool.ToolError, "Could not read the chip MAC"):
            tool.parse_mac("MAC: not-a-mac")

    def make_backup(self, directory: Path):
        backup = directory / "ats-mini.bin"
        backup.write_bytes(bytes(range(256)) * 32)
        device = {
            "chip": "esp32s3",
            "mac": "aa:bb:cc:dd:ee:ff",
            "flash_size_bytes": backup.stat().st_size,
            "flash_info": "Detected flash size: 8 MB",
        }
        manifest_path = tool.write_manifest(backup, device, "qspi")
        return backup, manifest_path

    def test_backup_manifest_round_trip(self):
        with tempfile.TemporaryDirectory() as temp:
            backup, manifest_path = self.make_backup(Path(temp))
            manifest, verified_backup = tool.load_and_verify_backup(manifest_path)
            self.assertEqual(verified_backup, backup)
            self.assertEqual(manifest["scope"], "full-flash")
            self.assertEqual(manifest["memory_profile"], "qspi")
            self.assertEqual(manifest["sha256"], hashlib.sha256(backup.read_bytes()).hexdigest())

    def test_backup_verifier_rejects_changed_image(self):
        with tempfile.TemporaryDirectory() as temp:
            backup, manifest_path = self.make_backup(Path(temp))
            backup.write_bytes(backup.read_bytes() + b"tamper")
            with self.assertRaisesRegex(tool.ToolError, "length does not match"):
                tool.load_and_verify_backup(manifest_path)

    def test_backup_verifier_rejects_digest_mismatch(self):
        with tempfile.TemporaryDirectory() as temp:
            backup, manifest_path = self.make_backup(Path(temp))
            backup.write_bytes(b"x" * backup.stat().st_size)
            with self.assertRaisesRegex(tool.ToolError, "SHA-256"):
                tool.load_and_verify_backup(manifest_path)

    def test_backup_verifier_rejects_partial_scope(self):
        with tempfile.TemporaryDirectory() as temp:
            _, manifest_path = self.make_backup(Path(temp))
            data = json.loads(manifest_path.read_text(encoding="utf-8"))
            data["scope"] = "project-only"
            manifest_path.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(tool.ToolError, "Only complete full-flash"):
                tool.load_and_verify_backup(manifest_path)

    def test_restore_is_blocked_before_device_access_by_default(self):
        with tempfile.TemporaryDirectory() as temp:
            _, manifest_path = self.make_backup(Path(temp))
            args = type("Args", (), {
                "manifest": str(manifest_path),
                "port": "COM1",
                "experimental_enable_restore": False,
                "confirm": "",
            })()
            with patch.object(tool, "identify") as identify:
                with self.assertRaisesRegex(tool.ToolError, "disabled by default"):
                    tool.cmd_restore(args)
                identify.assert_not_called()


if __name__ == "__main__":
    unittest.main()
