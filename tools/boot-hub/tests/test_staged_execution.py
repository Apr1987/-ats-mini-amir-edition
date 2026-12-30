import hashlib
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from execution_backend import ExecutionBackend, ExecutionPlan
from project_registry import InstalledProject, ProjectStatus
from dynamic_extent_allocator import Extent
from verified_package import PackageIdentity
from staged_execution import CHUNK_BYTES, StagingError, stage_and_verify


class MemoryTarget:
    def __init__(self, target_id="ota0", corrupt_readback=False, initial_data=b""):
        self.target_id = target_id
        self.corrupt_readback = corrupt_readback
        self.data = bytearray(initial_data)
        self.begin_calls = 0
        self.abort_calls = 0
        self.fail_write = False
        self.fail_begin = False

    @property
    def existing_size_bytes(self):
        return len(self.data)

    def begin(self, image_size_bytes):
        self.begin_calls += 1
        if self.fail_begin:
            raise RuntimeError("begin failed")
        self.data = bytearray(image_size_bytes)

    def write_chunk(self, offset, data):
        if self.fail_write:
            raise RuntimeError("write failed")
        self.data[offset : offset + len(data)] = data

    def abort(self):
        self.abort_calls += 1
        self.data.clear()

    def read_chunk(self, offset, length):
        chunk = bytes(self.data[offset : offset + length])
        if self.corrupt_readback and offset == 0 and chunk:
            chunk = bytes([chunk[0] ^ 0x01]) + chunk[1:]
        return chunk


def project_for(image):
    identity = PackageIdentity(
        "radio", "1.0", "ospi", len(image), hashlib.sha256(image).hexdigest(),
        "esp32-app-v1", 1,
    )
    from project_registry import InstalledProject
    return InstalledProject.from_verified_identity(
        identity, Extent(0x10000, ((len(image) + 0xFFF) // 0x1000) * 0x1000)
    )


class StagedExecutionTests(unittest.TestCase):
    def setUp(self):
        self.image = bytes((index % 251 for index in range(CHUNK_BYTES * 3 + 17)))
        self.project = project_for(self.image)
        self.plan = ExecutionPlan(ExecutionBackend.STAGED, "ota0")

    def test_stages_in_bounded_chunks_and_verifies_final_target(self):
        target = MemoryTarget()
        receipt = stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(receipt.project_id, "radio")
        self.assertEqual(receipt.sha256, hashlib.sha256(self.image).hexdigest())
        self.assertEqual(bytes(target.data), self.image)

    def test_exact_existing_target_is_reused_without_flash_write(self):
        target = MemoryTarget(initial_data=self.image)
        receipt = stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(receipt.sha256, hashlib.sha256(self.image).hexdigest())
        self.assertEqual(target.begin_calls, 0)
        self.assertEqual(bytes(target.data), self.image)

    def test_stale_existing_target_is_replaced_and_verified(self):
        target = MemoryTarget(initial_data=b"stale")
        stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(target.begin_calls, 1)
        self.assertEqual(bytes(target.data), self.image)

    def test_destination_corruption_is_detected(self):
        target = MemoryTarget(corrupt_readback=True)
        with self.assertRaisesRegex(StagingError, "independent read-back"):
            stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(target.abort_calls, 1)
        self.assertEqual(target.data, bytearray())

    def test_same_length_stale_target_is_not_reused(self):
        stale = bytes([self.image[0] ^ 0x01]) + self.image[1:]
        target = MemoryTarget(initial_data=stale)
        stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(target.begin_calls, 1)
        self.assertEqual(bytes(target.data), self.image)

    def test_partial_write_failure_aborts_target(self):
        target = MemoryTarget()
        target.fail_write = True
        with self.assertRaisesRegex(RuntimeError, "write failed"):
            stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(target.abort_calls, 1)
        self.assertEqual(target.data, bytearray())

    def test_begin_failure_still_attempts_target_abort(self):
        target = MemoryTarget()
        target.fail_begin = True
        with self.assertRaisesRegex(RuntimeError, "begin failed"):
            stage_and_verify(self.project, self.plan, self.image, target)
        self.assertEqual(target.abort_calls, 1)

    def test_source_corruption_is_rejected_before_target_write(self):
        target = MemoryTarget()
        tampered = bytes([self.image[0] ^ 0x01]) + self.image[1:]
        with self.assertRaisesRegex(StagingError, "Source image digest"):
            stage_and_verify(self.project, self.plan, tampered, target)
        self.assertEqual(target.data, bytearray())

    def test_target_identity_must_match_selected_plan(self):
        with self.assertRaisesRegex(StagingError, "not bound"):
            stage_and_verify(self.project, self.plan, self.image, MemoryTarget("ota1"))

    def test_direct_backend_is_not_implicitly_treated_as_staged(self):
        direct = ExecutionPlan(ExecutionBackend.DIRECT, "app-radio")
        with self.assertRaisesRegex(StagingError, "Only the staged"):
            stage_and_verify(self.project, direct, self.image, MemoryTarget("app-radio"))


if __name__ == "__main__":
    unittest.main()
