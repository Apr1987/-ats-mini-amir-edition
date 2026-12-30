import tempfile
import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from partition_audit import Partition, PartitionAuditError, audit_partitions, parse_size, read_partition_csv


class PartitionAuditTests(unittest.TestCase):
    def test_parse_size_units(self):
        self.assertEqual(parse_size("0x10000"), 0x10000)
        self.assertEqual(parse_size("8M"), 8 * 1024 * 1024)
        self.assertEqual(parse_size("64K"), 65536)

    def test_current_8mb_table_fits_8mb(self):
        csv_text = """# Name, Type, SubType, Offset, Size, Flags
nvs,data,nvs,0x9000,0x5000,
otadata,data,ota,0xe000,0x2000,
app0,app,ota_0,0x10000,0x300000,
app1,app,ota_1,0x310000,0x300000,
littlefs,data,littlefs,0x610000,0x1d0000,
settings,data,nvs,0x7e0000,0x10000,
coredump,data,coredump,0x7f0000,0x10000,
"""
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "partitions.csv"
            path.write_text(csv_text, encoding="utf-8")
            partitions = read_partition_csv(path)
        report = audit_partitions(partitions, 8 * 1024 * 1024)
        self.assertTrue(report["valid"], report["errors"])
        self.assertEqual(report["app_partition_count"], 2)

    def test_16mb_reports_upper_half_as_unassigned_not_available(self):
        partitions = [
            Partition("app0", "app", "ota_0", 0x10000, 0x300000),
            Partition("app1", "app", "ota_1", 0x310000, 0x300000),
        ]
        report = audit_partitions(partitions, 16 * 1024 * 1024)
        self.assertTrue(report["valid"], report["errors"])
        self.assertTrue(any(gap["end"] == 16 * 1024 * 1024 for gap in report["unassigned_gaps"]))
        self.assertTrue(any("not project storage" in warning for warning in report["warnings"]))

    def test_factory_manager_image_must_fit_factory_partition(self):
        partitions = [
            Partition("factory", "app", "factory", 0x10000, 0x300000),
            Partition("ota0", "app", "ota_0", 0x310000, 0x140000),
        ]
        report = audit_partitions(
            partitions, 16 * 1024 * 1024, factory_manager_image_size=0x120000
        )
        self.assertTrue(report["valid"], report["errors"])
        self.assertFalse(any("Factory app exists" in warning for warning in report["warnings"]))

        oversized = audit_partitions(
            partitions, 16 * 1024 * 1024, factory_manager_image_size=0x310000
        )
        self.assertFalse(oversized["valid"])
        self.assertTrue(any("does not fit Factory partition" in error for error in oversized["errors"]))

    def test_factory_manager_image_must_fit_ota0_partition(self):
        partitions = [
            Partition("factory", "app", "factory", 0x10000, 0x300000),
            Partition("ota0", "app", "ota_0", 0x310000, 0x140000),
        ]
        fits = audit_partitions(
            partitions, 8 * 1024 * 1024, factory_manager_image_size=0x120000
        )
        self.assertTrue(fits["valid"], fits["errors"])

        too_large_for_ota0 = audit_partitions(
            partitions, 8 * 1024 * 1024, factory_manager_image_size=0x150000
        )
        self.assertFalse(too_large_for_ota0["valid"])
        self.assertTrue(
            any("does not fit OTA0 partition" in error for error in too_large_for_ota0["errors"])
        )

    def test_factory_manager_image_check_is_required_to_clear_warning(self):
        partitions = [Partition("factory", "app", "factory", 0x10000, 0x300000)]
        report = audit_partitions(partitions, 16 * 1024 * 1024)
        self.assertTrue(any("no BOOT HUB manager image" in warning for warning in report["warnings"]))

    def test_overlap_is_rejected(self):
        partitions = [
            Partition("app0", "app", "ota_0", 0x10000, 0x200000),
            Partition("app1", "app", "ota_1", 0x200000, 0x200000),
        ]
        report = audit_partitions(partitions, 8 * 1024 * 1024)
        self.assertFalse(report["valid"])
        self.assertTrue(any("Overlap:" in error for error in report["errors"]))

    def test_app_alignment_is_enforced(self):
        report = audit_partitions(
            [Partition("app0", "app", "ota_0", 0x11000, 0x100000)],
            8 * 1024 * 1024,
        )
        self.assertFalse(report["valid"])
        self.assertTrue(any("aligned" in error for error in report["errors"]))

    def test_out_of_flash_partition_is_rejected(self):
        report = audit_partitions(
            [Partition("data", "data", "littlefs", 0x700000, 0x200000)],
            8 * 1024 * 1024,
        )
        self.assertFalse(report["valid"])
        self.assertTrue(any("beyond flash limit" in error for error in report["errors"]))


if __name__ == "__main__":
    unittest.main()
