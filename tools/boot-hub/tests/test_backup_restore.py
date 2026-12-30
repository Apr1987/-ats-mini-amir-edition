import hashlib
import json
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from backup_restore import BackupRestoreError, export_backup, restore_backup
from dynamic_extent_allocator import DynamicExtentAllocator
from project_registry import RedundantProjectRegistry
from repository_transaction import RepositoryTransactionCoordinator
from verified_package import (AuthenticatedPackageManifest, PackageIdentity, VerifiedPackageDescriptor, _issue_manifest_receipt, _issue_verification_receipt)


def verified(identity):
    receipt = _issue_verification_receipt(
        identity, verifier_id="test-verifier", key_id="test-key",
        signature_algorithm="test-only",
    )
    return VerifiedPackageDescriptor(identity, receipt)


class BackupRestoreTests(unittest.TestCase):
    def setUp(self):
        self.image = b"radio-image-backup!!"
        self.identity = PackageIdentity(
            "radio", "1.0", "ospi", len(self.image),
            hashlib.sha256(self.image).hexdigest(), "esp32-app-v1", 1,
        )
        self.descriptor = verified(self.identity)
        self.registry = RedundantProjectRegistry()
        self.registry.initialize()
        self.allocator = DynamicExtentAllocator(0x10000, 0x20000, erase_block_bytes=0x1000)
        self.repository = RepositoryTransactionCoordinator(self.allocator, self.registry)

    def test_verified_package_descriptor_enforces_device_size_and_protocol_bounds(self):
        too_large = PackageIdentity(
            "radio", "1.0", "ospi", 6 * 1024 * 1024 + 1,
            "a" * 64, "esp32-app-v1", 1,
        )
        with self.assertRaisesRegex(ValueError, "image size"):
            verified(too_large)
        bad_protocol = PackageIdentity(
            "radio", "1.0", "ospi", len(self.image),
            self.identity.sha256, "esp32-app-v1", 65536,
        )
        with self.assertRaisesRegex(ValueError, "manager protocol"):
            verified(bad_protocol)
        long_version = PackageIdentity(
            "radio", "v" * 25, "ospi", len(self.image),
            self.identity.sha256, "esp32-app-v1", 1,
        )
        with self.assertRaisesRegex(ValueError, "version"):
            verified(long_version)

    def test_unaligned_backup_images_are_rejected(self):
        for size in (3, 5, 18):
            with self.subTest(size=size):
                image = b"x" * size
                identity = PackageIdentity(
                    "radio", "1.0", "ospi", size,
                    hashlib.sha256(image).hexdigest(), "esp32-app-v1", 1,
                )
                with self.assertRaisesRegex(ValueError, "image size"):
                    verified(identity)

    def test_backup_header_rejects_unaligned_image_size(self):
        archive = export_backup("radio", self.descriptor, self.image)
        for size in (3, 5, len(self.image) - 1):
            with self.subTest(size=size):
                mutated = self._rewrite_header(
                    archive, lambda header, value=size: header.__setitem__("image_size_bytes", value)
                )
                calls = []
                with self.assertRaisesRegex(BackupRestoreError, "image size"):
                    restore_backup(mutated, lambda *args: calls.append(args), self.repository)
                self.assertEqual(calls, [])

    def test_signed_manifest_rejects_unaligned_image_sizes(self):
        for size in (3, 5, 18):
            with self.subTest(size=size):
                identity = PackageIdentity(
                    "radio", "1.0", "ospi", size, "a" * 64,
                    "esp32-app-v1", 1,
                )
                receipt = _issue_manifest_receipt(
                    identity, verifier_id="test-verifier", key_id="test-key",
                    signature_algorithm="test-only",
                )
                with self.assertRaisesRegex(ValueError, "image size"):
                    AuthenticatedPackageManifest(identity, receipt)

    def test_backup_export_rejects_unaligned_image_bytes(self):
        for image in (b"abc", b"12345", b"x" * 19):
            with self.subTest(size=len(image)):
                with self.assertRaisesRegex(BackupRestoreError, "image size"):
                    export_backup("radio", self.descriptor, image)

    def test_round_trip_reverifies_exact_image_before_install(self):
        archive = export_backup("radio", self.descriptor, self.image)
        calls = []
        def verifier(identity, image):
            calls.append((identity, image))
            return verified(identity)
        record = restore_backup(archive, verifier, self.repository)
        self.assertEqual(record.project_id, "radio")
        self.assertEqual(self.repository.image_for("radio"), self.image)
        self.assertEqual(calls, [(self.identity, self.image)])

    def test_tampered_image_is_rejected_before_verifier(self):
        archive = bytearray(export_backup("radio", self.descriptor, self.image))
        archive[-1] ^= 0x01
        with self.assertRaisesRegex(BackupRestoreError, "digest verification"):
            restore_backup(bytes(archive), lambda *_: self.descriptor, self.repository)
        self.assertIsNone(self.registry.get_project("radio"))

    def test_verifier_must_return_exact_identity(self):
        archive = export_backup("radio", self.descriptor, self.image)
        other = PackageIdentity(
            "other", "1.0", "ospi", len(self.image),
            self.identity.sha256, "esp32-app-v1", 1,
        )
        with self.assertRaisesRegex(BackupRestoreError, "exact backup"):
            restore_backup(archive, lambda *_: verified(other), self.repository)

    def test_project_identity_cannot_be_substituted_on_export(self):
        with self.assertRaisesRegex(BackupRestoreError, "does not match"):
            export_backup("other", self.descriptor, self.image)

    def test_export_rejects_project_id_too_long_for_device_registry(self):
        invalid = PackageIdentity(
            "a" + "b" * 31, "1.0", "ospi", len(self.image),
            hashlib.sha256(self.image).hexdigest(), "esp32-app-v1", 1,
        )
        with self.assertRaisesRegex(ValueError, "project ID"):
            verified(invalid)

    def test_project_id_with_trailing_hyphen_is_rejected_by_device_grammar(self):
        identity = PackageIdentity(
            "radio-", "1.0", "ospi", len(self.image),
            hashlib.sha256(self.image).hexdigest(), "esp32-app-v1", 1,
        )
        with self.assertRaisesRegex(ValueError, "project ID"):
            verified(identity)

    def test_invalid_export_identity_is_rejected(self):
        with self.assertRaisesRegex(BackupRestoreError, "project ID"):
            export_backup("../radio", self.descriptor, self.image)


    def _rewrite_header(self, archive, mutate):
        magic, header_size = struct.unpack(">8sI", archive[:12])
        start = 12
        header = json.loads(archive[start:start + header_size])
        mutate(header)
        encoded = json.dumps(header, sort_keys=True, separators=(",", ":")).encode()
        return struct.pack(">8sI", magic, len(encoded)) + encoded + archive[start + header_size:]

    def test_invalid_identity_metadata_is_rejected_before_verifier(self):
        archive = export_backup("radio", self.descriptor, self.image)
        for key, value in (
            ("project_id", "../radio"),
            ("version", ""),
            ("board_variant", "unknown"),
            ("image_size_bytes", True),
            ("sha256", "z" * 64),
            ("image_format", "raw"),
            ("minimum_manager_protocol", True),
        ):
            with self.subTest(key=key):
                mutated = self._rewrite_header(
                    archive, lambda header, k=key, v=value: header.__setitem__(k, v)
                )
                calls = []
                with self.assertRaises(BackupRestoreError):
                    restore_backup(mutated, lambda *args: calls.append(args), self.repository)
                self.assertEqual(calls, [])

    def test_duplicate_metadata_keys_are_rejected(self):
        archive = export_backup("radio", self.descriptor, self.image)
        magic, header_size = struct.unpack(">8sI", archive[:12])
        header_bytes = archive[12:12 + header_size]
        duplicate = header_bytes[:-1] + b', "schema": 1}'
        malformed = struct.pack(">8sI", magic, len(duplicate)) + duplicate + archive[12 + header_size:]
        calls = []
        with self.assertRaises(BackupRestoreError):
            restore_backup(malformed, lambda *args: calls.append(args), self.repository)
        self.assertEqual(calls, [])

    def test_truncated_archive_is_rejected(self):
        with self.assertRaises(BackupRestoreError):
            restore_backup(b"AMIR", lambda *_: self.descriptor, self.repository)


    # Regression: implementation exceptions must never bypass the restore error boundary.
    def test_verifier_exception_is_reported_as_authentication_failure(self):
        archive = export_backup("radio", self.descriptor, self.image)
        calls = []

        def broken_verifier(identity, image):
            calls.append((identity, image))
            raise RuntimeError("internal verifier detail")

        with self.assertRaisesRegex(BackupRestoreError, "could not authenticate"):
            restore_backup(archive, broken_verifier, self.repository)
        self.assertEqual(calls, [(self.identity, self.image)])
        self.assertIsNone(self.registry.get_project("radio"))
        self.assertEqual(self.repository.stored_image_ids, ())

    def test_non_callable_verifier_is_rejected_before_repository_access(self):
        archive = export_backup("radio", self.descriptor, self.image)
        with self.assertRaisesRegex(BackupRestoreError, "trusted package verifier"):
            restore_backup(archive, None, self.repository)
        self.assertIsNone(self.registry.get_project("radio"))

    def test_wrong_repository_type_is_rejected(self):
        archive = export_backup("radio", self.descriptor, self.image)
        with self.assertRaisesRegex(BackupRestoreError, "repository transaction coordinator"):
            restore_backup(archive, lambda identity, image: verified(identity), object())


if __name__ == "__main__":
    unittest.main()
