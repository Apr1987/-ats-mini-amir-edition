import hashlib
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from dynamic_extent_allocator import DynamicExtentAllocator
from execution_backend import BackendCapabilities, ProjectExecutionRequirements, select_execution_backend
from project_registry import RedundantProjectRegistry, RegistryError
from repository_transaction import RepositoryTransactionCoordinator, RepositoryTransactionError
from verified_package import PackageIdentity, VerifiedPackageDescriptor, _issue_verification_receipt


def aligned(data):
    return data + (aligned(b"\\x00") * ((-len(data)) % 4))


def verified_package(project_id, version, image):
    identity = PackageIdentity(
        project_id=project_id,
        version=version,
        board_variant="ospi",
        image_size_bytes=len(image),
        sha256=hashlib.sha256(image).hexdigest(),
        image_format="esp32-app-v1",
        minimum_manager_protocol=1,
    )
    receipt = _issue_verification_receipt(
        identity,
        verifier_id="unit-test-verifier",
        key_id="test-key",
        signature_algorithm="test-only",
    )
    return VerifiedPackageDescriptor(identity, receipt)


class RepositoryTransactionTests(unittest.TestCase):
    def setUp(self):
        self.allocator = DynamicExtentAllocator(
            0x10000, 0x20000, erase_block_bytes=0x1000
        )
        self.registry = RedundantProjectRegistry()
        self.registry.initialize()
        self.repo = RepositoryTransactionCoordinator(self.allocator, self.registry)

    def test_install_commits_registry_and_image_after_hash_check(self):
        image = aligned(b"radio firmware v1")
        record = self.repo.install(verified_package("radio", "1.0", image), image)
        self.assertEqual(record.version, "1.0")
        self.assertEqual(self.repo.image_for("radio"), image)
        self.assertEqual(self.registry.load()[0].projects, (record,))

    def test_failed_install_rolls_back_extent_and_staged_bytes(self):
        image = aligned(b"radio firmware")
        with self.assertRaisesRegex(RepositoryTransactionError, "interruption"):
            self.repo.install(
                verified_package("radio", "1.0", image), image, fail_after_stage=True
            )
        self.assertEqual(self.allocator.free_bytes, self.allocator.pool.length)
        self.assertEqual(self.repo.stored_image_ids, ())
        self.assertEqual(self.registry.load()[0].projects, ())

    def test_bad_image_hash_is_rejected_before_allocation(self):
        image = aligned(b"correct")
        package = verified_package("radio", "1.0", image)
        with self.assertRaisesRegex(RepositoryTransactionError, "byte count|hash"):
            self.repo.install(package, aligned(b"tampered"))
        self.assertEqual(self.allocator.free_bytes, self.allocator.pool.length)

    def test_update_keeps_old_image_until_registry_commit(self):
        old = aligned(b"radio-v1")
        new = aligned(b"radio-v2-expanded")
        self.repo.install(verified_package("radio", "1.0", old), old)
        old_free = self.allocator.free_bytes
        updated = self.repo.update(verified_package("radio", "2.0", new), new)
        self.assertEqual(updated.version, "2.0")
        self.assertEqual(self.repo.image_for("radio"), new)
        self.assertEqual(self.allocator.free_bytes, old_free - (
            ((len(new) + 0xFFF) // 0x1000) * 0x1000
            - ((len(old) + 0xFFF) // 0x1000) * 0x1000
        ))

    def test_failed_update_preserves_previous_version(self):
        old = aligned(b"radio-v1")
        new = aligned(b"radio-v2")
        self.repo.install(verified_package("radio", "1.0", old), old)
        before_free = self.allocator.free_bytes
        with self.assertRaisesRegex(RepositoryTransactionError, "interruption"):
            self.repo.update(
                verified_package("radio", "2.0", new), new, fail_after_stage=True
            )
        self.assertEqual(self.repo.image_for("radio"), old)
        self.assertEqual(self.registry.load()[0].projects[0].version, "1.0")
        self.assertEqual(self.allocator.free_bytes, before_free)

    def test_repeating_same_update_is_idempotent(self):
        image = aligned(b"radio-v1")
        self.repo.install(verified_package("radio", "1.0", image), image)
        before_free = self.allocator.free_bytes
        result = self.repo.update(verified_package("radio", "1.0", image), image)
        self.assertEqual(result.version, "1.0")
        self.assertEqual(self.allocator.free_bytes, before_free)

    def test_same_version_with_different_bytes_is_rejected(self):
        old = aligned(b"radio-v1")
        changed = aligned(b"radio-v1-modified")
        self.repo.install(verified_package("radio", "1.0", old), old)
        with self.assertRaisesRegex(RepositoryTransactionError, "without changing the version"):
            self.repo.update(verified_package("radio", "1.0", changed), changed)
        self.assertEqual(self.repo.image_for("radio"), old)

    def test_uninstall_respects_boot_protection(self):
        image = aligned(b"radio")
        self.repo.install(verified_package("radio", "1.0", image), image)
        with self.assertRaisesRegex(RegistryError, "active boot"):
            self.repo.uninstall("radio", protected_project_ids={"radio"})
        self.assertEqual(self.repo.image_for("radio"), image)
        self.repo.uninstall("radio")
        self.assertEqual(self.allocator.free_bytes, self.allocator.pool.length)

    def test_registry_install_failure_releases_staged_extent(self):
        image = aligned(b"radio-registry-failure")
        original_install = self.registry.install

        def failed_install(record):
            raise RegistryError("simulated registry commit failure")

        self.registry.install = failed_install
        before_free = self.allocator.free_bytes
        with self.assertRaisesRegex(RegistryError, "simulated registry commit failure"):
            self.repo.install(verified_package("radio", "1.0", image), image)
        self.registry.install = original_install
        self.assertEqual(self.allocator.free_bytes, before_free)
        self.assertEqual(self.repo.stored_image_ids, ())
        self.assertIsNone(self.registry.get_project("radio"))

    def test_registry_update_failure_preserves_old_image_and_releases_new_extent(self):
        old = aligned(b"radio-stable-v1")
        new = aligned(b"radio-candidate-v2")
        self.repo.install(verified_package("radio", "1.0", old), old)
        before_free = self.allocator.free_bytes
        original_update = self.registry.update

        def failed_update(record):
            raise RegistryError("simulated registry update failure")

        self.registry.update = failed_update
        with self.assertRaisesRegex(RegistryError, "simulated registry update failure"):
            self.repo.update(verified_package("radio", "2.0", new), new)
        self.registry.update = original_update
        self.assertEqual(self.repo.image_for("radio"), old)
        self.assertEqual(self.registry.get_project("radio").version, "1.0")
        self.assertEqual(self.allocator.free_bytes, before_free)
        self.assertEqual(len(self.repo.stored_image_ids), 1)

    def test_registry_uninstall_failure_keeps_image_allocation(self):
        image = aligned(b"radio-uninstall-guard")
        self.repo.install(verified_package("radio", "1.0", image), image)
        before_free = self.allocator.free_bytes
        original_uninstall = self.registry.uninstall

        def failed_uninstall(project_id, *, protected_project_ids=None):
            raise RegistryError("simulated registry uninstall failure")

        self.registry.uninstall = failed_uninstall
        with self.assertRaisesRegex(RegistryError, "simulated registry uninstall failure"):
            self.repo.uninstall("radio")
        self.registry.uninstall = original_uninstall
        self.assertEqual(self.repo.image_for("radio"), image)
        self.assertEqual(self.registry.get_project("radio").version, "1.0")
        self.assertEqual(self.allocator.free_bytes, before_free)

    def test_install_commit_then_raise_retains_registry_referenced_image(self):
        image = aligned(b"radio-commit-uncertain")
        original_install = self.registry.install

        def commit_then_raise(record):
            original_install(record)
            raise RegistryError("simulated lost commit acknowledgement")

        self.registry.install = commit_then_raise
        with self.assertRaisesRegex(RepositoryTransactionError, "committed image retained"):
            self.repo.install(verified_package("radio", "1.0", image), image)
        self.assertEqual(self.registry.get_project("radio").sha256, hashlib.sha256(image).hexdigest())
        self.assertEqual(self.repo.image_for("radio"), image)
        self.assertEqual(len(self.repo.stored_image_ids), 1)

    def test_update_commit_then_raise_retains_new_image_and_old_recovery_copy(self):
        old = aligned(b"radio-commit-old")
        new = aligned(b"radio-commit-new-expanded")
        self.repo.install(verified_package("radio", "1.0", old), old)
        original_update = self.registry.update

        def commit_then_raise(record):
            original_update(record)
            raise RegistryError("simulated lost update acknowledgement")

        self.registry.update = commit_then_raise
        with self.assertRaisesRegex(RepositoryTransactionError, "new image retained"):
            self.repo.update(verified_package("radio", "2.0", new), new)
        self.assertEqual(self.registry.get_project("radio").version, "2.0")
        self.assertEqual(self.repo.image_for("radio"), new)
        # Old bytes are deliberately retained: cleanup can be retried after
        # registry state has been reconciled, but cannot endanger the new image.
        self.assertEqual(len(self.repo.stored_image_ids), 2)

    def test_update_registry_read_failure_retains_both_staged_allocations(self):
        old = aligned(b"radio-read-old")
        new = aligned(b"radio-read-new-expanded")
        self.repo.install(verified_package("radio", "1.0", old), old)
        original_update = self.registry.update
        original_get = self.registry.get_project
        read_count = 0

        def commit_then_raise(record):
            original_update(record)
            raise RegistryError("simulated lost update acknowledgement")

        def unreadable_registry(project_id):
            nonlocal read_count
            read_count += 1
            if read_count == 1:
                return original_get(project_id)  # initial preflight read
            raise RegistryError("simulated registry read failure")

        self.registry.update = commit_then_raise
        self.registry.get_project = unreadable_registry
        with self.assertRaisesRegex(RepositoryTransactionError, "both allocations retained"):
            self.repo.update(verified_package("radio", "2.0", new), new)
        self.assertEqual(len(self.repo.stored_image_ids), 2)
        self.assertGreater(self.allocator.free_bytes, 0)
        self.registry.get_project = original_get

    def test_backend_policy_is_separate_from_repository_location(self):
        image = aligned(b"radio")
        self.repo.install(verified_package("radio", "1.0", image), image)
        plan = select_execution_backend(
            ProjectExecutionRequirements("radio", allows_direct=False),
            BackendCapabilities(False, None, True, "ota0"),
            image_size_bytes=len(image),
            available_staging_bytes=4096,
        )
        self.assertEqual(plan.target_id, "ota0")
        self.assertEqual(self.repo.image_for("radio"), image)


if __name__ == "__main__":
    unittest.main()
