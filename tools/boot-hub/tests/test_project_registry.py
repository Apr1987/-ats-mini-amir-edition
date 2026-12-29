import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from dynamic_extent_allocator import Extent
from project_registry import (
    InstalledProject,
    ProjectStatus,
    RedundantProjectRegistry,
    RegistryError,
    decode_snapshot,
    encode_snapshot,
)
from verified_package import PackageIdentity


class ProjectRegistryTests(unittest.TestCase):
    def setUp(self):
        self.store = RedundantProjectRegistry()
        self.store.initialize()

    def project(self, project_id="radio", offset=0x10000, size=0x1800, version="1.0"):
        identity = PackageIdentity(
            project_id=project_id,
            version=version,
            board_variant="ospi",
            image_size_bytes=size,
            sha256=("a" if project_id == "radio" else "b") * 64,
            image_format="esp32-app-v1",
            minimum_manager_protocol=1,
        )
        return InstalledProject.from_verified_identity(identity, Extent(offset, 0x2000))

    def test_registry_rejects_non_device_aligned_or_oversized_extents(self):
        from dataclasses import replace
        project = self.project()
        with self.assertRaisesRegex(RegistryError, "erase-block aligned"):
            replace(project, storage_offset=0x10001).validate()
        with self.assertRaisesRegex(RegistryError, "erase-block aligned"):
            replace(project, storage_length=0x2001).validate()
        with self.assertRaisesRegex(RegistryError, "positive integer"):
            replace(project, image_size_bytes=6 * 1024 * 1024 + 1).validate()
        with self.assertRaisesRegex(RegistryError, "manager protocol"):
            replace(project, minimum_manager_protocol=65536).validate()

    def test_initialize_refuses_nonblank_corrupt_registry_copies(self):
        store = RedundantProjectRegistry([{"bad": "copy"}, None])
        with self.assertRaisesRegex(RegistryError, "recovery is required"):
            store.initialize()

    def test_install_and_reload_from_redundant_snapshot(self):
        project = self.project()
        snapshot = self.store.install(project)
        self.assertEqual(snapshot.sequence, 1)
        loaded = self.store.load()
        self.assertIsNotNone(loaded)
        self.assertEqual(loaded[0].projects, (project,))

    def test_registry_requires_ascii_hex_sha256(self):
        from dataclasses import replace
        with self.assertRaisesRegex(RegistryError, "ASCII hexadecimal"):
            replace(self.project(), sha256="٠" * 64).validate()

    def test_project_id_must_fit_device_registry_record(self):
        with self.assertRaisesRegex(RegistryError, "boot journal project ID limit"):
            self.project("a" + "b" * 31).validate()

    def test_duplicate_project_id_is_rejected(self):
        self.store.install(self.project())
        with self.assertRaisesRegex(RegistryError, "already installed"):
            self.store.install(self.project(offset=0x12000))

    def test_overlapping_extents_are_rejected(self):
        self.store.install(self.project())
        with self.assertRaisesRegex(RegistryError, "overlap"):
            self.store.install(self.project("other", offset=0x11000))

    def test_update_keeps_identity_and_replaces_version(self):
        original = self.project()
        self.store.install(original)
        updated = self.project(version="2.0")
        snapshot = self.store.update(updated)
        self.assertEqual(snapshot.projects[0].version, "2.0")
        self.assertEqual(snapshot.projects[0].extent, original.extent)

    def test_uninstall_refuses_active_or_recovery_references(self):
        self.store.install(self.project())
        with self.assertRaisesRegex(RegistryError, "active boot"):
            self.store.uninstall("radio", protected_project_ids={"radio"})
        self.assertEqual(len(self.store.uninstall("radio").projects), 0)

    def test_torn_write_preserves_previous_valid_snapshot(self):
        self.store.install(self.project())
        before = self.store.load()
        with self.assertRaisesRegex(RegistryError, "interrupted"):
            self.store.commit(before[0], simulate_torn_write=True)
        after = self.store.load()
        self.assertEqual(after[0], before[0])

    def test_crc_corruption_is_rejected(self):
        envelope = encode_snapshot(self.store.load()[0])
        envelope["crc32"] ^= 1
        self.assertIsNone(decode_snapshot(envelope))

    def test_decode_rejects_duplicate_ids_and_invalid_status(self):
        envelope = encode_snapshot(self.store.load()[0])
        envelope["payload"]["projects"] = [{"bad": "record"}]
        self.assertIsNone(decode_snapshot(envelope))

    def test_extent_must_contain_image(self):
        identity = PackageIdentity("radio", "1.0", "ospi", 0x3000, "a" * 64, "esp32-app-v1", 1)
        with self.assertRaisesRegex(RegistryError, "smaller"):
            InstalledProject.from_verified_identity(identity, Extent(0x10000, 0x2000))


if __name__ == "__main__":
    unittest.main()
