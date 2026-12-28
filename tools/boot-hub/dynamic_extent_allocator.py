from __future__ import annotations

from dataclasses import dataclass


class ExtentAllocationError(ValueError):
    """Raised when a dynamic project-pool allocation is unsafe or impossible."""


@dataclass(frozen=True, order=True)
class Extent:
    """A half-open byte range [offset, offset + length)."""

    offset: int
    length: int

    @property
    def end(self) -> int:
        return self.offset + self.length


@dataclass(frozen=True)
class Allocation:
    allocation_id: str
    extent: Extent
    requested_bytes: int


class DynamicExtentAllocator:
    """Deterministic best-fit allocator model for a bounded project-image pool.

    This class is deliberately host-only: it performs no flash, filesystem,
    persistence, erase, or write operations. Its state is volatile and must not
    be mistaken for a durable on-device allocation journal.
    """

    def __init__(
        self,
        pool_offset: int,
        pool_length: int,
        *,
        erase_block_bytes: int,
        reserved: tuple[Extent, ...] = (),
    ) -> None:
        for name, value in (
            ("pool_offset", pool_offset),
            ("pool_length", pool_length),
            ("erase_block_bytes", erase_block_bytes),
        ):
            if type(value) is not int:
                raise ExtentAllocationError(f"{name} must be an integer.")
        if pool_offset < 0 or pool_length <= 0 or erase_block_bytes <= 0:
            raise ExtentAllocationError("Pool geometry and erase block must be positive.")
        if pool_offset % erase_block_bytes or pool_length % erase_block_bytes:
            raise ExtentAllocationError("Pool geometry must be erase-block aligned.")

        self._pool = Extent(pool_offset, pool_length)
        self._block = erase_block_bytes
        self._allocations: dict[str, Allocation] = {}
        self._reserved: list[Extent] = []
        self._free: list[Extent] = [self._pool]

        for extent in sorted(reserved):
            self._validate_extent(extent)
            self._subtract_free(extent)
            self._reserved.append(extent)
        self._assert_invariants()

    @property
    def pool(self) -> Extent:
        return self._pool

    @property
    def allocations(self) -> tuple[Allocation, ...]:
        return tuple(sorted(self._allocations.values(), key=lambda item: item.extent.offset))

    @property
    def free_extents(self) -> tuple[Extent, ...]:
        return tuple(sorted(self._free))

    @property
    def free_bytes(self) -> int:
        return sum(item.length for item in self._free)

    @property
    def largest_free_extent(self) -> int:
        return max((item.length for item in self._free), default=0)

    def allocate(self, allocation_id: str, requested_bytes: int) -> Allocation:
        if not isinstance(allocation_id, str) or not allocation_id.strip():
            raise ExtentAllocationError("Allocation ID must be a non-empty string.")
        if allocation_id in self._allocations:
            raise ExtentAllocationError(f"Duplicate allocation ID: {allocation_id}.")
        if type(requested_bytes) is not int or requested_bytes <= 0:
            raise ExtentAllocationError("Requested size must be a positive integer.")

        aligned = self._align_up(requested_bytes, self._block)
        candidates: list[tuple[int, int, int, Extent]] = []
        for free in self._free:
            start = self._align_up(free.offset, self._block)
            end = start + aligned
            if end <= free.end:
                waste = free.length - aligned
                candidates.append((waste, start, free.end, free))

        if not candidates:
            raise ExtentAllocationError(
                "No contiguous erase-aligned extent can satisfy this allocation."
            )

        _, start, _, _ = min(candidates, key=lambda item: (item[0], item[1]))
        extent = Extent(start, aligned)
        self._subtract_free(extent)
        allocation = Allocation(allocation_id, extent, requested_bytes)
        self._allocations[allocation_id] = allocation
        self._assert_invariants()
        return allocation

    def release(self, allocation_id: str) -> Allocation:
        if not isinstance(allocation_id, str) or not allocation_id.strip():
            raise ExtentAllocationError("Allocation ID must be a non-empty string.")
        allocation = self._allocations.pop(allocation_id, None)
        if allocation is None:
            raise ExtentAllocationError(f"Unknown allocation ID: {allocation_id}.")
        self._free.append(allocation.extent)
        self._coalesce()
        self._assert_invariants()
        return allocation

    def _align_up(self, value: int, alignment: int) -> int:
        return ((value + alignment - 1) // alignment) * alignment

    def _validate_extent(self, extent: Extent) -> None:
        if not isinstance(extent, Extent):
            raise ExtentAllocationError("Reserved entries must be Extent values.")
        if type(extent.offset) is not int or type(extent.length) is not int:
            raise ExtentAllocationError("Reserved extent values must be integers.")
        if extent.length <= 0 or extent.offset % self._block or extent.length % self._block:
            raise ExtentAllocationError("Reserved extents must be positive and erase aligned.")
        if extent.offset < self._pool.offset or extent.end > self._pool.end:
            raise ExtentAllocationError("Reserved extent lies outside the project pool.")

    def _subtract_free(self, occupied: Extent) -> None:
        remaining: list[Extent] = []
        covered = False
        for free in self._free:
            if occupied.end <= free.offset or occupied.offset >= free.end:
                remaining.append(free)
                continue
            if occupied.offset < free.offset or occupied.end > free.end:
                raise ExtentAllocationError("Occupied extents overlap or exceed free space.")
            covered = True
            if free.offset < occupied.offset:
                remaining.append(Extent(free.offset, occupied.offset - free.offset))
            if occupied.end < free.end:
                remaining.append(Extent(occupied.end, free.end - occupied.end))
        if not covered:
            raise ExtentAllocationError("Occupied extent is already reserved or allocated.")
        self._free = sorted(remaining)

    def _coalesce(self) -> None:
        merged: list[Extent] = []
        for extent in sorted(self._free):
            if merged and merged[-1].end == extent.offset:
                previous = merged[-1]
                merged[-1] = Extent(previous.offset, previous.length + extent.length)
            else:
                merged.append(extent)
        self._free = merged

    def _assert_invariants(self) -> None:
        occupied = [*self._reserved, *(item.extent for item in self._allocations.values())]
        all_ranges = sorted([*self._free, *occupied])
        cursor = self._pool.offset
        for extent in all_ranges:
            if extent.offset != cursor or extent.length <= 0:
                raise AssertionError("Allocator ranges overlap or leave an untracked gap.")
            cursor = extent.end
        if cursor != self._pool.end:
            raise AssertionError("Allocator ranges do not cover the complete pool.")
