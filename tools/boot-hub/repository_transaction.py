from __future__ import annotations

import hashlib

from dynamic_extent_allocator import DynamicExtentAllocator, ExtentAllocationError
from project_registry import InstalledProject, RedundantProjectRegistry, RegistryError
from verified_package import VerifiedPackageDescriptor


class RepositoryTransactionError(RuntimeError):
    """Raised when a host-side repository transaction cannot complete safely."""


class RepositoryTransactionCoordinator:
    """Host-only transaction model joining allocation, verified bytes and registry.

    Image bytes are held in memory. This class performs no flash or filesystem I/O
    and is not a power-fail-safe device implementation.
    """

    def __init__(
        self,
        allocator: DynamicExtentAllocator,
        registry: RedundantProjectRegistry,
    ) -> None:
        if not isinstance(allocator, DynamicExtentAllocator):
            raise TypeError("A dynamic extent allocator is required.")
        if not isinstance(registry, RedundantProjectRegistry):
            raise TypeError("A project registry is required.")
        if registry.load() is None:
            raise RepositoryTransactionError("Initialize or recover the registry first.")
        self._allocator = allocator
        self._registry = registry
        self._images: dict[str, bytes] = {}
        self._allocation_ids: dict[str, str] = {}

    @property
    def stored_image_ids(self) -> tuple[str, ...]:
        return tuple(sorted(self._images))

    def install(
        self,
        package: VerifiedPackageDescriptor,
        image: bytes,
        *,
        fail_after_stage: bool = False,
    ) -> InstalledProject:
        identity, payload = self._validate_package(package, image)
        project_id = identity.project_id
        allocation_id = self._allocation_id(project_id, identity.version, identity.sha256)
        if project_id in self._allocation_ids:
            raise RepositoryTransactionError("Project is already managed; use update.")
        allocation = self._allocator.allocate(allocation_id, len(payload))
        record: InstalledProject | None = None
        try:
            self._images[allocation_id] = payload
            if fail_after_stage:
                raise RepositoryTransactionError("Simulated interruption after image staging.")
            if hashlib.sha256(self._images[allocation_id]).hexdigest() != identity.sha256.lower():
                raise RepositoryTransactionError("Staged image hash verification failed.")
            record = InstalledProject.from_verified_identity(identity, allocation.extent)
            self._registry.install(record)
            self._allocation_ids[project_id] = allocation_id
            return record
        except Exception as exc:
            # A registry write may have reached durable state before its caller
            # observed an error. Reconcile before releasing the staged image.
            try:
                committed = self._registry.get_project(project_id)
            except Exception as read_exc:
                raise RepositoryTransactionError(
                    "Registry commit outcome is unknown; staged allocation retained for recovery."
                ) from read_exc
            if record is not None and committed == record:
                self._allocation_ids[project_id] = allocation_id
                raise RepositoryTransactionError(
                    "Registry commit outcome was uncertain; committed image retained."
                ) from exc
            self._images.pop(allocation_id, None)
            try:
                self._allocator.release(allocation_id)
            except ExtentAllocationError:
                pass
            raise

    def update(
        self,
        package: VerifiedPackageDescriptor,
        image: bytes,
        *,
        fail_after_stage: bool = False,
    ) -> InstalledProject:
        identity, payload = self._validate_package(package, image)
        project_id = identity.project_id
        old_allocation_id = self._allocation_ids.get(project_id)
        if old_allocation_id is None:
            raise RepositoryTransactionError("Project is not managed; use install.")
        old_record = self._registry.get_project(project_id)
        if old_record is None:
            raise RepositoryTransactionError("Registry and repository allocation state disagree.")
        if old_record.version == identity.version:
            if old_record.sha256 == identity.sha256.lower():
                return old_record
            raise RepositoryTransactionError("Refusing to replace image bytes without changing the version.")
        allocation_id = self._allocation_id(project_id, identity.version, identity.sha256)
        allocation = self._allocator.allocate(allocation_id, len(payload))
        record: InstalledProject | None = None
        try:
            self._images[allocation_id] = payload
            if fail_after_stage:
                raise RepositoryTransactionError("Simulated interruption after update staging.")
            if hashlib.sha256(self._images[allocation_id]).hexdigest() != identity.sha256.lower():
                raise RepositoryTransactionError("Staged update hash verification failed.")
            record = InstalledProject.from_verified_identity(identity, allocation.extent)
            self._registry.update(record)
        except Exception as exc:
            # Preserve both copies unless a successful registry read proves the
            # new record was not committed. A failed read is an ambiguous commit.
            try:
                current = self._registry.get_project(project_id)
            except Exception as read_exc:
                raise RepositoryTransactionError(
                    "Registry update outcome is unknown; both allocations retained for recovery."
                ) from read_exc
            if record is not None and current == record:
                self._allocation_ids[project_id] = allocation_id
                raise RepositoryTransactionError(
                    "Registry update outcome was uncertain; new image retained."
                ) from exc
            self._images.pop(allocation_id, None)
            try:
                self._allocator.release(allocation_id)
            except ExtentAllocationError:
                pass
            raise

        # Registry now points at the verified new image. Only now retire the old copy.
        self._allocation_ids[project_id] = allocation_id
        self._images.pop(old_allocation_id, None)
        self._allocator.release(old_allocation_id)
        return record

    def uninstall(
        self,
        project_id: str,
        *,
        protected_project_ids: set[str] | None = None,
    ) -> None:
        allocation_id = self._allocation_ids.get(project_id)
        if allocation_id is None:
            raise RepositoryTransactionError("Project is not managed by this repository.")
        self._registry.uninstall(
            project_id, protected_project_ids=protected_project_ids
        )
        self._allocation_ids.pop(project_id, None)
        self._images.pop(allocation_id, None)
        self._allocator.release(allocation_id)

    def image_for(self, project_id: str) -> bytes:
        allocation_id = self._allocation_ids.get(project_id)
        if allocation_id is None or allocation_id not in self._images:
            raise RepositoryTransactionError("Project image is not available.")
        return self._images[allocation_id]

    @staticmethod
    def _allocation_id(project_id: str, version: str, sha256: str) -> str:
        return f"project:{project_id}:{version}:{sha256[:16]}"

    @staticmethod
    def _validate_package(
        package: VerifiedPackageDescriptor, image: bytes
    ):
        if not isinstance(package, VerifiedPackageDescriptor):
            raise RepositoryTransactionError("A verifier-issued package descriptor is required.")
        if not isinstance(image, bytes):
            raise RepositoryTransactionError("Package image must be immutable bytes.")
        identity = package.identity
        if len(image) != identity.image_size_bytes:
            raise RepositoryTransactionError("Image byte count does not match the verified manifest.")
        if hashlib.sha256(image).hexdigest() != identity.sha256.lower():
            raise RepositoryTransactionError("Image bytes do not match the verified package hash.")
        return identity, image
