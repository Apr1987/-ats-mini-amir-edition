import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from dynamic_extent_allocator import (
    DynamicExtentAllocator,
    Extent,
    ExtentAllocationError,
)


class DynamicExtentAllocatorTests(unittest.TestCase):
    def make_allocator(self, reserved=()):
        return DynamicExtentAllocator(
            0x10000, 0x10000, erase_block_bytes=0x1000,
            reserved=tuple(reserved),
        )

    def test_best_fit_allocates_contiguous_aligned_extent(self):
        allocator = self.make_allocator()
        first = allocator.allocate("radio", 0x1801)
        self.assertEqual(first.extent, Extent(0x10000, 0x2000))
        self.assertEqual(first.requested_bytes, 0x1801)
        self.assertEqual(first.extent.offset % 0x1000, 0)
        self.assertEqual(first.extent.length % 0x1000, 0)

    def test_reserved_region_is_never_allocated(self):
        allocator = self.make_allocator((Extent(0x14000, 0x2000),))
        allocation = allocator.allocate("radio", 0x1000)
        self.assertNotEqual(allocation.extent, Extent(0x14000, 0x1000))
        self.assertEqual(allocator.free_bytes, 0xD000)

    def test_best_fit_prefers_smallest_sufficient_hole(self):
        allocator = self.make_allocator((Extent(0x13000, 0x3000), Extent(0x19000, 0x7000)))
        allocation = allocator.allocate("small", 0x1000)
        self.assertEqual(allocation.extent.offset, 0x10000)

    def test_fragmentation_rejects_request_even_when_total_free_is_large(self):
        allocator = self.make_allocator((
            Extent(0x11000, 0x1000),
            Extent(0x13000, 0x1000),
            Extent(0x15000, 0x1000),
            Extent(0x17000, 0x1000),
            Extent(0x19000, 0x1000),
            Extent(0x1B000, 0x1000),
            Extent(0x1D000, 0x1000),
            Extent(0x1F000, 0x1000),
        ))
        self.assertGreaterEqual(allocator.free_bytes, 0x8000)
        with self.assertRaisesRegex(ExtentAllocationError, "contiguous"):
            allocator.allocate("too-large", 0x2000)

    def test_release_coalesces_adjacent_space(self):
        allocator = self.make_allocator()
        a = allocator.allocate("a", 0x2000)
        b = allocator.allocate("b", 0x2000)
        allocator.release("a")
        allocator.release("b")
        self.assertEqual(allocator.free_extents, (allocator.pool,))
        self.assertEqual(allocator.free_bytes, allocator.pool.length)

    def test_duplicate_and_unknown_ids_are_rejected(self):
        allocator = self.make_allocator()
        allocator.allocate("a", 0x1000)
        with self.assertRaisesRegex(ExtentAllocationError, "Duplicate"):
            allocator.allocate("a", 0x1000)
        with self.assertRaisesRegex(ExtentAllocationError, "Unknown"):
            allocator.release("missing")

    def test_invalid_size_and_boolean_are_rejected(self):
        allocator = self.make_allocator()
        for value in (0, -1, True, 1.5):
            with self.subTest(value=value):
                with self.assertRaises(ExtentAllocationError):
                    allocator.allocate("bad-" + str(value), value)

    def test_pool_geometry_must_be_erase_aligned(self):
        with self.assertRaisesRegex(ExtentAllocationError, "erase-block aligned"):
            DynamicExtentAllocator(0x10001, 0x10000, erase_block_bytes=0x1000)

    def test_reserved_extents_must_be_inside_pool_and_non_overlapping(self):
        with self.assertRaisesRegex(ExtentAllocationError, "outside"):
            self.make_allocator((Extent(0x0F000, 0x1000),))
        with self.assertRaisesRegex(ExtentAllocationError, "overlap|already reserved"):
            self.make_allocator((Extent(0x11000, 0x3000), Extent(0x12000, 0x1000)))

    def test_release_restores_exact_requested_capacity_accounting(self):
        allocator = self.make_allocator()
        before = allocator.free_bytes
        allocation = allocator.allocate("image", 0x1234)
        self.assertEqual(before - allocator.free_bytes, 0x2000)
        allocator.release("image")
        self.assertEqual(allocator.free_bytes, before)
        self.assertEqual(allocation.requested_bytes, 0x1234)


if __name__ == "__main__":
    unittest.main()
