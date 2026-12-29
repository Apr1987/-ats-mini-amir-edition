import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from boot_control import RedundantBootStore
from dynamic_extent_allocator import DynamicExtentAllocator
from execution_backend import BackendCapabilities, ExecutionBackend
from launch_coordinator import LaunchCoordinator, LaunchPlanningError
from project_registry import RedundantProjectRegistry
from repository_transaction import RepositoryTransactionCoordinator
from verified_package import PackageIdentity, VerifiedPackageDescriptor, _issue_verification_receipt
import hashlib


def descriptor(image):
    identity = PackageIdentity(
        "radio", "1.0", "ospi", len(image), hashlib.sha256(image).hexdigest(),
        "esp32-app-v1", 1,
    )
    receipt = _issue_verification_receipt(
        identity, verifier_id="test", key_id="test", signature_algorithm="test-only"
    )
    return VerifiedPackageDescriptor(identity, receipt)


class LaunchCoordinatorTests(unittest.TestCase):
    def setUp(self):
        self.registry = RedundantProjectRegistry()
        self.registry.initialize()
        self.boot = RedundantBootStore()
        self.boot.initialize()
        allocator = DynamicExtentAllocator(0x10000, 0x10000, erase_block_bytes=0x1000)
        repository = RepositoryTransactionCoordinator(allocator, self.registry)
        image = b"radio-image"
        repository.install(descriptor(image), image)
        self.launch = LaunchCoordinator(self.registry, self.boot)

    def test_prepare_launch_plans_staged_target_without_committing_boot_intent(self):
        request = self.launch.prepare_launch(
            "radio",
            BackendCapabilities(False, None, True, "ota0"),
            board_variant="ospi",
            available_staging_bytes=0x1000,
        )
        self.assertEqual(request.execution.backend, ExecutionBackend.STAGED)
        self.assertEqual(request.execution.target_id, "ota0")
        self.assertIsNone(self.boot.load()[0].launch_request_project_id)
        record = self.launch.commit_launch(request, target_verified=True)
        self.assertEqual(record.launch_request_project_id, "radio")

    def test_unverified_execution_target_cannot_commit_boot_intent(self):
        request = self.launch.prepare_launch(
            "radio", BackendCapabilities(False, None, True, "ota0"),
            board_variant="ospi", available_staging_bytes=0x1000,
        )
        before = self.boot.load()[0]
        with self.assertRaisesRegex(LaunchPlanningError, "independently verified"):
            self.launch.commit_launch(request, target_verified=False)
        self.assertEqual(self.boot.load()[0], before)

    def test_direct_is_not_selected_by_default(self):
        request = self.launch.prepare_launch(
            "radio",
            BackendCapabilities(True, "app-radio", True, "ota0"),
            board_variant="ospi",
            available_staging_bytes=0x1000,
        )
        self.assertEqual(request.execution.backend, ExecutionBackend.STAGED)

    def test_direct_can_be_explicitly_preferred(self):
        request = self.launch.prepare_launch(
            "radio",
            BackendCapabilities(True, "app-radio", True, "ota0"),
            board_variant="ospi",
            prefer_direct=True,
            available_staging_bytes=0x1000,
        )
        self.assertEqual(request.execution.backend, ExecutionBackend.DIRECT)

    def test_uninstalled_project_is_rejected_without_boot_record_change(self):
        before = self.boot.load()[0]
        with self.assertRaisesRegex(LaunchPlanningError, "not installed"):
            self.launch.prepare_launch(
                "missing",
                BackendCapabilities(False, None, True, "ota0"),
                board_variant="ospi",
                available_staging_bytes=0x1000,
            )
        self.assertEqual(self.boot.load()[0], before)

    def test_wrong_board_variant_is_rejected(self):
        with self.assertRaisesRegex(LaunchPlanningError, "different board"):
            self.launch.prepare_launch(
                "radio",
                BackendCapabilities(False, None, True, "ota0"),
                board_variant="qspi",
                available_staging_bytes=0x1000,
            )

    def test_insufficient_staging_capacity_fails_closed(self):
        before = self.boot.load()[0]
        with self.assertRaises(LaunchPlanningError):
            self.launch.prepare_launch(
                "radio",
                BackendCapabilities(False, None, True, "ota0"),
                board_variant="ospi",
                available_staging_bytes=1,
            )
        self.assertEqual(self.boot.load()[0], before)


if __name__ == "__main__":
    unittest.main()
