import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from install_transaction import InstallState, InstallTransaction, TransactionError
from verified_package import (
    AuthenticatedPackageManifest,
    PackageIdentity,
    VerifiedPackageDescriptor,
    _issue_manifest_receipt,
    _issue_verification_receipt,
)


class InstallTransactionTests(unittest.TestCase):
    def make_identity(self):
        return PackageIdentity(
            project_id="sample-radio",
            version="1.0.0",
            board_variant="ospi",
            image_size_bytes=1024,
            sha256="a" * 64,
            image_format="esp32-app-v1",
            minimum_manager_protocol=1,
        )

    def make_manifest(self, identity=None):
        identity = identity or self.make_identity()
        receipt = _issue_manifest_receipt(
            identity,
            verifier_id="catalog-verifier",
            key_id="catalog-key",
            signature_algorithm="test-only",
        )
        return AuthenticatedPackageManifest(identity=identity, receipt=receipt)

    def make_verified_package(self, identity=None):
        identity = identity or self.make_identity()
        receipt = _issue_verification_receipt(
            identity,
            verifier_id="test-verifier",
            key_id="test-key",
            signature_algorithm="test-only",
        )
        return VerifiedPackageDescriptor(identity=identity, receipt=receipt)

    def make_transaction(self, **kwargs):
        values = {
            "expected_size": 1024,
            "expected_sha256": "a" * 64,
            "target_slot_id": "slot-new",
            "preserve_slot_id": "slot-old",
            "expected_manifest": self.make_manifest(),
        }
        values.update(kwargs)
        return InstallTransaction(**values)

    def verify(self, tx, verified_package=None):
        tx.finish_download(1024)
        tx.verify_package(
            sha256_matches=True,
            board_matches=True,
            image_header_valid=True,
            verified_package=verified_package or self.make_verified_package(),
        )

    def test_manifest_rejects_package_bytes_receipt(self):
        identity = self.make_identity()
        package_receipt = _issue_verification_receipt(
            identity, verifier_id="package-verifier", key_id="package-key",
            signature_algorithm="test-only",
        )
        with self.assertRaisesRegex(TypeError, "signed-manifest"):
            AuthenticatedPackageManifest(identity=identity, receipt=package_receipt)

    def test_happy_path_commits_registry_only_after_readback(self):
        tx = self.make_transaction()
        tx.start_download()
        self.verify(tx)
        tx.begin_write()
        tx.finish_write()
        tx.verify_readback(matches_expected=True)
        tx.commit_registry()
        tx.complete()
        self.assertEqual(tx.state, InstallState.COMPLETE)

    def test_write_before_verification_is_blocked(self):
        tx = self.make_transaction()
        tx.start_download()
        with self.assertRaises(TransactionError):
            tx.begin_write()

    def test_wrong_download_size_fails(self):
        tx = self.make_transaction()
        tx.start_download()
        with self.assertRaisesRegex(TransactionError, "size mismatch"):
            tx.finish_download(1000)
        self.assertEqual(tx.state, InstallState.FAILED)

    def test_missing_verified_descriptor_fails_after_download(self):
        tx = self.make_transaction()
        tx.start_download()
        tx.finish_download(1024)
        with self.assertRaisesRegex(TransactionError, "after download"):
            tx.verify_package(
                sha256_matches=True,
                board_matches=True,
                image_header_valid=True,
                verified_package=None,
            )
        self.assertEqual(tx.state, InstallState.FAILED)

    def test_verified_identity_must_match_signed_manifest(self):
        tx = self.make_transaction()
        tx.start_download()
        tx.finish_download(1024)
        altered = PackageIdentity(
            project_id="different-project",
            version="1.0.0",
            board_variant="ospi",
            image_size_bytes=1024,
            sha256="a" * 64,
            image_format="esp32-app-v1",
            minimum_manager_protocol=1,
        )
        with self.assertRaisesRegex(TransactionError, "differs from the signed manifest"):
            tx.verify_package(
                sha256_matches=True,
                board_matches=True,
                image_header_valid=True,
                verified_package=self.make_verified_package(altered),
            )
        self.assertEqual(tx.state, InstallState.FAILED)

    def test_transaction_rejects_manifest_digest_mismatch_before_download(self):
        tx = self.make_transaction(expected_sha256="b" * 64)
        with self.assertRaisesRegex(TransactionError, "does not match"):
            tx.start_download()
        self.assertEqual(tx.state, InstallState.NEW)

    def test_bad_board_fails_before_write(self):
        tx = self.make_transaction()
        tx.start_download()
        tx.finish_download(1024)
        with self.assertRaisesRegex(TransactionError, "board compatibility"):
            tx.verify_package(
                sha256_matches=True,
                board_matches=False,
                image_header_valid=True,
                verified_package=self.make_verified_package(),
            )

    def test_readback_failure_prevents_registry_commit(self):
        tx = self.make_transaction()
        tx.start_download()
        self.verify(tx)
        tx.begin_write()
        tx.finish_write()
        with self.assertRaisesRegex(TransactionError, "read-back"):
            tx.verify_readback(matches_expected=False)
        with self.assertRaises(TransactionError):
            tx.commit_registry()

    def test_invalid_expected_digest_fails_before_download(self):
        tx = self.make_transaction(expected_sha256="not-a-digest")
        with self.assertRaisesRegex(TransactionError, "64 hexadecimal"):
            tx.start_download()
        self.assertEqual(tx.state, InstallState.NEW)

    def test_side_by_side_update_cannot_overwrite_preserved_slot(self):
        tx = self.make_transaction(
            target_slot_id="slot-old",
            preserve_slot_id="slot-old",
        )
        with self.assertRaisesRegex(TransactionError, "cannot overwrite"):
            tx.start_download()

    def test_in_place_update_cannot_claim_to_preserve_another_slot(self):
        tx = self.make_transaction(
            target_slot_id="slot-new",
            preserve_slot_id="slot-old",
            in_place=True,
            backup_verified=True,
        )
        with self.assertRaisesRegex(TransactionError, "cannot claim to preserve"):
            tx.start_download()

    def test_verification_results_must_be_explicit_booleans(self):
        tx = self.make_transaction()
        tx.start_download()
        tx.finish_download(1024)
        with self.assertRaisesRegex(TransactionError, "explicit booleans"):
            tx.verify_package(
                sha256_matches="yes",
                board_matches=True,
                image_header_valid=True,
                verified_package=self.make_verified_package(),
            )
        self.assertEqual(tx.state, InstallState.FAILED)

    def test_readback_result_must_be_explicit_boolean(self):
        tx = self.make_transaction()
        tx.start_download()
        self.verify(tx)
        tx.begin_write()
        tx.finish_write()
        with self.assertRaisesRegex(TransactionError, "explicit boolean"):
            tx.verify_readback(matches_expected=1)
        self.assertEqual(tx.state, InstallState.FAILED)

    def test_in_place_update_requires_backup_before_download(self):
        tx = self.make_transaction(
            target_slot_id="slot-old",
            preserve_slot_id=None,
            in_place=True,
            backup_verified=False,
        )
        with self.assertRaisesRegex(TransactionError, "verified backup"):
            tx.start_download()

    def test_in_place_update_accepts_verified_backup(self):
        tx = self.make_transaction(
            target_slot_id="slot-old",
            preserve_slot_id=None,
            in_place=True,
            backup_verified=True,
        )
        tx.start_download()
        self.verify(tx)
        tx.begin_write()
        self.assertEqual(tx.state, InstallState.WRITING)


if __name__ == "__main__":
    unittest.main()
