from __future__ import annotations

import json
import re
import zlib
from dataclasses import asdict, dataclass
from enum import Enum
from typing import Any

from dynamic_extent_allocator import Extent
from verified_package import PackageIdentity


_PROJECT_ID = re.compile(r"^[a-z0-9][a-z0-9-]{1,46}$")


class RegistryError(RuntimeError):
    """Raised when a project-registry operation cannot be committed safely."""


class ProjectStatus(str, Enum):
    INSTALLED = "installed"
    DISABLED = "disabled"


@dataclass(frozen=True)
class InstalledProject:
    project_id: str
    version: str
    board_variant: str
    image_size_bytes: int
    sha256: str
    image_format: str
    minimum_manager_protocol: int
    storage_offset: int
    storage_length: int
    status: ProjectStatus = ProjectStatus.INSTALLED

    @classmethod
    def from_verified_identity(
        cls, identity: PackageIdentity, extent: Extent
    ) -> "InstalledProject":
        if not isinstance(identity, PackageIdentity) or not isinstance(extent, Extent):
            raise RegistryError("A package identity and allocated extent are required.")
        if extent.length < identity.image_size_bytes:
            raise RegistryError("Allocated extent is smaller than the package image.")
        return cls(
            project_id=identity.project_id,
            version=identity.version,
            board_variant=identity.board_variant,
            image_size_bytes=identity.image_size_bytes,
            sha256=identity.sha256.lower(),
            image_format=identity.image_format,
            minimum_manager_protocol=identity.minimum_manager_protocol,
            storage_offset=extent.offset,
            storage_length=extent.length,
        )

    @property
    def extent(self) -> Extent:
        return Extent(self.storage_offset, self.storage_length)

    def validate(self) -> None:
        if not isinstance(self.project_id, str) or not _PROJECT_ID.fullmatch(self.project_id):
            raise RegistryError("Project ID is invalid or exceeds the device registry limit.")
        if not isinstance(self.version, str) or not self.version.strip() or len(self.version) > 24:
            raise RegistryError("Project version must not be empty.")
        if self.board_variant not in {"ospi", "qspi"}:
            raise RegistryError("Unsupported board variant.")
        if type(self.image_size_bytes) is not int or not 0 < self.image_size_bytes <= 6 * 1024 * 1024:
            raise RegistryError("Image size must be a positive integer.")
        if type(self.storage_offset) is not int or self.storage_offset < 0x10000 or self.storage_offset % 0x1000:
            raise RegistryError("Storage offset must be outside registry metadata and erase-block aligned.")
        if (type(self.storage_length) is not int or self.storage_length < self.image_size_bytes
                or self.storage_length <= 0 or self.storage_length % 0x1000):
            raise RegistryError("Storage extent must contain the image and be erase-block aligned.")
        if self.image_format != "esp32-app-v1":
            raise RegistryError("Unsupported image format.")
        if type(self.minimum_manager_protocol) is not int or not 0 <= self.minimum_manager_protocol <= 65535:
            raise RegistryError("Manager protocol must be non-negative.")
        if not isinstance(self.sha256, str) or len(self.sha256) != 64:
            raise RegistryError("SHA-256 must contain exactly 64 hexadecimal characters.")
        try:
            int(self.sha256, 16)
        except ValueError as exc:
            raise RegistryError("SHA-256 must contain exactly 64 hexadecimal characters.") from exc
        if not isinstance(self.status, ProjectStatus):
            raise RegistryError("Invalid project status.")


@dataclass(frozen=True)
class RegistrySnapshot:
    schema_version: int = 1
    sequence: int = 0
    projects: tuple[InstalledProject, ...] = ()


def _snapshot_payload(snapshot: RegistrySnapshot) -> dict[str, Any]:
    return {
        "schema_version": snapshot.schema_version,
        "sequence": snapshot.sequence,
        "projects": [
            {
                **asdict(project),
                "status": project.status.value,
            }
            for project in sorted(snapshot.projects, key=lambda item: item.project_id)
        ],
    }


def encode_snapshot(snapshot: RegistrySnapshot) -> dict[str, Any]:
    payload = _snapshot_payload(snapshot)
    canonical = json.dumps(payload, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("ascii")
    return {"payload": payload, "crc32": zlib.crc32(canonical) & 0xFFFFFFFF}


def decode_snapshot(envelope: Any) -> RegistrySnapshot | None:
    if not isinstance(envelope, dict):
        return None
    payload, crc = envelope.get("payload"), envelope.get("crc32")
    if not isinstance(payload, dict) or type(crc) is not int:
        return None
    try:
        if set(payload) != {"schema_version", "sequence", "projects"}:
            return None
        if type(payload["schema_version"]) is not int or payload["schema_version"] != 1:
            return None
        if type(payload["sequence"]) is not int or payload["sequence"] < 0:
            return None
        if not isinstance(payload["projects"], list):
            return None
        projects = []
        for raw in payload["projects"]:
            if not isinstance(raw, dict):
                return None
            expected = {
                "project_id", "version", "board_variant", "image_size_bytes",
                "sha256", "image_format", "minimum_manager_protocol",
                "storage_offset", "storage_length", "status",
            }
            if set(raw) != expected:
                return None
            fields = dict(raw)
            fields["status"] = ProjectStatus(fields["status"])
            project = InstalledProject(**fields)
            project.validate()
            projects.append(project)
        if len({project.project_id for project in projects}) != len(projects):
            return None
        ordered = tuple(sorted(projects, key=lambda item: item.project_id))
        snapshot = RegistrySnapshot(payload["schema_version"], payload["sequence"], ordered)
        if encode_snapshot(snapshot)["crc32"] != crc:
            return None
        return snapshot
    except (KeyError, TypeError, ValueError, RegistryError):
        return None


class RedundantProjectRegistry:
    """Host-only two-copy registry model; not a flash persistence implementation."""

    def __init__(self, copies: list[Any] | None = None):
        self.copies = list(copies) if copies is not None else [None, None]
        if len(self.copies) != 2:
            raise RegistryError("Exactly two registry copies are required.")

    def load(self) -> tuple[RegistrySnapshot, int] | None:
        valid = [(decode_snapshot(item), index) for index, item in enumerate(self.copies)]
        valid = [(snapshot, index) for snapshot, index in valid if snapshot is not None]
        if not valid:
            return None
        if len(valid) == 1:
            return valid[0]
        a, b = valid
        if a[0].sequence == b[0].sequence:
            return a if a[0] == b[0] else None
        return a if a[0].sequence > b[0].sequence else b

    def initialize(self) -> RegistrySnapshot:
        if self.load() is not None:
            raise RegistryError("Registry is already initialized.")
        initial = RegistrySnapshot()
        self.copies[0] = encode_snapshot(initial)
        if decode_snapshot(self.copies[0]) != initial:
            raise RegistryError("Initial registry read-back verification failed.")
        return initial

    def commit(
        self, snapshot: RegistrySnapshot, *, simulate_torn_write: bool = False
    ) -> RegistrySnapshot:
        current = self.load()
        if current is None:
            raise RegistryError("No valid registry snapshot; recovery is required.")
        current_snapshot, current_index = current
        if current_snapshot.sequence >= (1 << 64) - 1:
            raise RegistryError("Registry sequence exhausted; migration is required.")
        normalized = RegistrySnapshot(
            schema_version=1,
            sequence=current_snapshot.sequence + 1,
            projects=tuple(sorted(snapshot.projects, key=lambda item: item.project_id)),
        )
        self._validate_snapshot(normalized)
        target = 1 - current_index
        envelope = encode_snapshot(normalized)
        if simulate_torn_write:
            self.copies[target] = {"payload": envelope["payload"], "crc32": 0}
            raise RegistryError("Simulated interrupted registry write.")
        self.copies[target] = envelope
        if decode_snapshot(self.copies[target]) != normalized:
            raise RegistryError("Registry read-back verification failed.")
        return normalized

    def install(self, project: InstalledProject) -> RegistrySnapshot:
        project.validate()
        current = self._require_current()
        if any(item.project_id == project.project_id for item in current.projects):
            raise RegistryError("Project ID is already installed; use update.")
        if any(
            project.extent.offset < item.extent.end
            and item.extent.offset < project.extent.end
            for item in current.projects
        ):
            raise RegistryError("Project storage extent overlaps an installed project.")
        return self.commit(RegistrySnapshot(projects=(*current.projects, project)))

    def update(self, project: InstalledProject) -> RegistrySnapshot:
        project.validate()
        current = self._require_current()
        previous = next((item for item in current.projects if item.project_id == project.project_id), None)
        if previous is None:
            raise RegistryError("Cannot update a project that is not installed.")
        if project.extent != previous.extent and any(
            project.extent.offset < item.extent.end
            and item.extent.offset < project.extent.end
            for item in current.projects if item.project_id != project.project_id
        ):
            raise RegistryError("Updated project extent overlaps another installed project.")
        return self.commit(RegistrySnapshot(projects=tuple(
            project if item.project_id == project.project_id else item
            for item in current.projects
        )))

    def uninstall(self, project_id: str, *, protected_project_ids: set[str] | None = None) -> RegistrySnapshot:
        current = self._require_current()
        if protected_project_ids is not None and project_id in protected_project_ids:
            raise RegistryError("Project is referenced by an active boot or recovery record.")
        if not any(item.project_id == project_id for item in current.projects):
            raise RegistryError("Project is not installed.")
        return self.commit(RegistrySnapshot(projects=tuple(
            item for item in current.projects if item.project_id != project_id
        )))

    def get_project(self, project_id: str) -> InstalledProject | None:
        if not isinstance(project_id, str) or not project_id.strip():
            raise RegistryError("Project ID must not be empty.")
        current = self._require_current()
        return next((item for item in current.projects if item.project_id == project_id), None)

    def _require_current(self) -> RegistrySnapshot:
        current = self.load()
        if current is None:
            raise RegistryError("No valid registry snapshot; initialize or recover first.")
        return current[0]

    @staticmethod
    def _validate_snapshot(snapshot: RegistrySnapshot) -> None:
        if snapshot.schema_version != 1 or snapshot.sequence < 0:
            raise RegistryError("Invalid registry snapshot header.")
        ids = set()
        projects = sorted(snapshot.projects, key=lambda item: item.extent.offset)
        previous_end = -1
        for project in projects:
            project.validate()
            if project.project_id in ids:
                raise RegistryError("Duplicate project ID in registry.")
            if project.extent.offset < previous_end:
                raise RegistryError("Project storage extents overlap.")
            ids.add(project.project_id)
            previous_end = project.extent.end
