import hashlib
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from boot_control import RedundantBootStore
from dataclasses import replace
from dynamic_extent_allocator import DynamicExtentAllocator
from execution_backend import BackendCapabilities, ExecutionBackend
from launch_coordinator import LaunchCoordinator, LaunchPlanningError
from project_registry import InstalledProject, ProjectStatus, RedundantProjectRegistry
from repository_transaction import RepositoryTransactionCoordinator
from staged_execution import stage_and_verify
from verified_package import PackageIdentity, VerifiedPackageDescriptor, _issue_verification_receipt


def descriptor(image):
    identity = PackageIdentity(
        "radio", "1.0", "ospi", len(image), hashlib.sha256(image).hexdigest(),
        "esp32-app-v1", 1,
    )
    receipt = _issue_verification_receipt(
        identity, verifier_id="test", key_id="test", signature_algorithm="test-only"
    )
    return VerifiedPackageDescriptor(identity, receipt)


class MemoryTarget:
    target_id = "ota0"

    def __init__(self):
        self.data = bytearray()

    def begin(self, image_size_bytes):
        self.data = bytearray(image_size_bytes)

    def write_chunk(self, offset, data):
        self.data[offset:offset + len(data)] = data

    def read_chunk(self, offset, length):
        return bytes(self.data[offset:offset + length])

    def abort(self):
        self.data.clear()


class LaunchCoordinatorTests(unittest.TestCase):
    def setUp(self):
        self.registry = RedundantProjectRegistry()
        self.registry.initialize()
        self.boot = RedundantBootStore()
        self.boot.initialize()
        allocator = DynamicExtentAllocator(0x10000, 0x10000, erase_block_bytes=0x1000)
        self.repository = RepositoryTransactionCoordinator(allocator, self.registry)
        self.image = b"radio-image!"
        self.project = self.repository.install(descriptor(self.image), self.image)
        self.launch = LaunchCoordinator(self.registry, self.boot)

    def prepare(self):
        return self.launch.prepare_launch(
            "radio",
            BackendCapabilities(False, None, True, "ota0"),
            board_variant="ospi",
            available_staging_bytes=0x1000,
        )

    def test_prepare_does_not_commit_intent_and_verified_target_does(self):
        request = self.prepare()
        self.assertEqual(request.execution.backend, ExecutionBackend.STAGED)
        self.assertEqual(request.execution.target_id, "ota0")
        self.assertIsNone(self.boot.load()[0].launch_request_project_id)
        target = stage_and_verify(self.project, request.execution, self.image, MemoryTarget())
        record = self.launch.commit_launch(request, verified_target=target)
        self.assertEqual(record.launch_request_project_id, "radio")

    def test_unverified_boolean_cannot_commit_boot_intent(self):
        request = self.prepare()
        before = self.boot.load()[0]
        with self.assertRaises(LaunchPlanningError):
            self.launch.commit_launch(request, verified_target=True)
        self.assertEqual(self.boot.load()[0], before)

    def test_mismatched_target_identity_cannot_commit(self):
        request = self.prepare()
        from staged_execution import VerifiedExecutionTarget
        wrong = VerifiedExecutionTarget(
            "other", self.project.version, self.project.sha256,
            self.project.image_size_bytes, request.execution.backend,
            request.execution.target_id,
        )
        before = self.boot.load()[0]
        with self.assertRaisesRegex(LaunchPlanningError, "does not match"):
            self.launch.commit_launch(request, verified_target=wrong)
        self.assertEqual(self.boot.load()[0], before)

    def test_project_change_after_preparation_is_rejected(self):
        request = self.prepare()
        target = stage_and_verify(self.project, request.execution, self.image, MemoryTarget())
        self.registry.update(replace(self.project, status=ProjectStatus.DISABLED))
        with self.assertRaisesRegex(LaunchPlanningError, "changed"):
            self.launch.commit_launch(request, verified_target=target)

    def test_direct_is_not_selected_by_default(self):
        request = self.launch.prepare_launch(
            "radio",
            BackendCapabilities(True, "app-radio", True, "ota0"),
            board_variant="ospi",
            available_staging_bytes=0x1000,
        )
        self.assertEqual(request.execution.backend, ExecutionBackend.STAGED)

    def test_direct_can_be_explicitly_preferred_but_has_no_staged_receipt(self):
        request = self.launch.prepare_launch(
            "radio",
            BackendCapabilities(True, "app-radio", True, "ota0"),
            board_variant="ospi",
            prefer_direct=True,
            available_staging_bytes=0x1000,
        )
        self.assertEqual(request.execution.backend, ExecutionBackend.DIRECT)
        with self.assertRaises(LaunchPlanningError):
            self.launch.commit_launch(request, verified_target=True)

    def test_uninstalled_project_is_rejected(self):
        with self.assertRaisesRegex(LaunchPlanningError, "not installed"):
            self.launch.prepare_launch(
                "missing", BackendCapabilities(False, None, True, "ota0"),
                board_variant="ospi", available_staging_bytes=0x1000,
            )

    def test_wrong_board_variant_is_rejected(self):
        with self.assertRaisesRegex(LaunchPlanningError, "different board"):
            self.launch.prepare_launch(
                "radio", BackendCapabilities(False, None, True, "ota0"),
                board_variant="qspi", available_staging_bytes=0x1000,
            )

    def test_insufficient_staging_capacity_fails_closed(self):
        before = self.boot.load()[0]
        with self.assertRaises(LaunchPlanningError):
            self.launch.prepare_launch(
                "radio", BackendCapabilities(False, None, True, "ota0"),
                board_variant="ospi", available_staging_bytes=1,
            )
        self.assertEqual(self.boot.load()[0], before)


if __name__ == "__main__":
    unittest.main()
