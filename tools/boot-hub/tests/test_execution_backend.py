import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from execution_backend import (
    BackendCapabilities,
    ExecutionBackend,
    ExecutionPolicyError,
    ProjectExecutionRequirements,
    select_execution_backend,
)


class ExecutionBackendTests(unittest.TestCase):
    def test_prefers_direct_when_supported(self):
        plan = select_execution_backend(
            ProjectExecutionRequirements("radio"),
            BackendCapabilities(True, "app-radio", True, "ota0"),
        )
        self.assertEqual(plan.backend, ExecutionBackend.DIRECT)
        self.assertEqual(plan.target_id, "app-radio")

    def test_falls_back_to_staged_when_direct_is_unavailable(self):
        plan = select_execution_backend(
            ProjectExecutionRequirements("radio"),
            BackendCapabilities(False, None, True, "ota0"),
            image_size_bytes=1000,
            available_staging_bytes=1000,
        )
        self.assertEqual(plan.backend, ExecutionBackend.STAGED)

    def test_project_can_forbid_direct(self):
        plan = select_execution_backend(
            ProjectExecutionRequirements("radio", allows_direct=False),
            BackendCapabilities(True, "app-radio", True, "ota0"),
            image_size_bytes=1000,
            available_staging_bytes=1000,
        )
        self.assertEqual(plan.backend, ExecutionBackend.STAGED)

    def test_project_can_forbid_staged(self):
        plan = select_execution_backend(
            ProjectExecutionRequirements("radio", allows_staged=False),
            BackendCapabilities(True, "app-radio", True, "ota0"),
        )
        self.assertEqual(plan.backend, ExecutionBackend.DIRECT)

    def test_staged_capacity_is_checked(self):
        with self.assertRaisesRegex(ExecutionPolicyError, "No safe"):
            select_execution_backend(
                ProjectExecutionRequirements("radio", allows_direct=False),
                BackendCapabilities(False, None, True, "ota0"),
                image_size_bytes=0x3000,
                available_staging_bytes=0x2000,
            )

    def test_prefers_staged_when_requested(self):
        plan = select_execution_backend(
            ProjectExecutionRequirements("radio"),
            BackendCapabilities(True, "app-radio", True, "ota0"),
            prefer_direct=False,
            image_size_bytes=1000,
            available_staging_bytes=1000,
        )
        self.assertEqual(plan.backend, ExecutionBackend.STAGED)

    def test_staged_backend_requires_measured_capacity(self):
        with self.assertRaisesRegex(ExecutionPolicyError, "No safe"):
            select_execution_backend(
                ProjectExecutionRequirements("radio", allows_direct=False),
                BackendCapabilities(False, None, True, "ota0"),
            )

    def test_no_backend_fails_closed(self):
        with self.assertRaises(ExecutionPolicyError):
            select_execution_backend(
                ProjectExecutionRequirements("radio"),
                BackendCapabilities(False, None, False, None),
            )


if __name__ == "__main__":
    unittest.main()
