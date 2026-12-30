from __future__ import annotations

import hashlib
from dataclasses import dataclass
from typing import Protocol

from execution_backend import ExecutionBackend, ExecutionPlan
from project_registry import InstalledProject, ProjectStatus


CHUNK_BYTES = 1024


class StagingError(RuntimeError):
    """Raised when a staged execution target cannot be proven exact."""


class StagingTarget(Protocol):
    """Minimal adapter contract; a device adapter must bind this to OTA APIs."""

    @property
    def target_id(self) -> str: ...

    def begin(self, image_size_bytes: int) -> None: ...

    def write_chunk(self, offset: int, data: bytes) -> None: ...

    def read_chunk(self, offset: int, length: int) -> bytes: ...

    def abort(self) -> None: ...

    # Optional capability: expose the exact existing target image length.
    # When present, stage_and_verify may avoid erase/write only after a full
    # read-back digest matches the selected installed project.


@dataclass(frozen=True)
class VerifiedExecutionTarget:
    project_id: str
    version: str
    sha256: str
    image_size_bytes: int
    backend: ExecutionBackend
    target_id: str
    verification_scope: str = "readback-sha256-v1"


def stage_and_verify(
    project: InstalledProject,
    plan: ExecutionPlan,
    source_image: bytes,
    target: StagingTarget,
) -> VerifiedExecutionTarget:
    """Copy an exact installed image to a target and independently verify read-back.

    This is a host-testable orchestration contract, not an ESP-IDF OTA adapter.
    It deliberately refuses Direct execution: Direct needs its own bootloader proof.
    """
    if not isinstance(project, InstalledProject):
        raise StagingError("A committed installed-project record is required.")
    try:
        project.validate()
    except Exception as exc:
        raise StagingError("Installed project metadata is invalid for this device.") from exc
    if project.status is not ProjectStatus.INSTALLED:
        raise StagingError("Disabled projects cannot be staged for execution.")
    if not isinstance(plan, ExecutionPlan):
        raise StagingError("A selected execution plan is required.")
    if plan.backend is not ExecutionBackend.STAGED:
        raise StagingError("Only the staged backend is supported by this adapter.")
    if not isinstance(source_image, bytes):
        raise StagingError("Source image must be immutable bytes.")
    if len(source_image) != project.image_size_bytes:
        raise StagingError("Source image length does not match the installed record.")
    if hashlib.sha256(source_image).hexdigest() != project.sha256.lower():
        raise StagingError("Source image digest does not match the installed record.")
    if (
        not isinstance(plan.target_id, str) or not plan.target_id.strip()
        or not isinstance(target.target_id, str) or target.target_id != plan.target_id
    ):
        raise StagingError("Staging adapter is not bound to the selected target.")
    abort_target = getattr(target, "abort", None)
    if not callable(abort_target):
        raise StagingError("Staging adapter must provide an abort operation.")

    # Reuse an already-staged image only when the adapter can prove its exact
    # length and a complete read-back digest. A matching source receipt alone
    # is never enough to skip destination verification.
    reused_existing = False
    existing_size = getattr(target, "existing_size_bytes", None)
    if existing_size == len(source_image):
        existing_digest = hashlib.sha256()
        for offset in range(0, len(source_image), CHUNK_BYTES):
            expected_length = min(CHUNK_BYTES, len(source_image) - offset)
            chunk = target.read_chunk(offset, expected_length)
            if not isinstance(chunk, bytes) or len(chunk) != expected_length:
                raise StagingError("Existing staging target returned an invalid read-back.")
            existing_digest.update(chunk)
        reused_existing = existing_digest.hexdigest() == project.sha256.lower()

    write_started = False
    try:
        source_digest = hashlib.sha256()
        if not reused_existing:
            # Mark the target dirty before begin(): a failed begin may still
            # have allocated or erased a destination region.
            write_started = True
            target.begin(len(source_image))
            for offset in range(0, len(source_image), CHUNK_BYTES):
                chunk = source_image[offset : offset + CHUNK_BYTES]
                source_digest.update(chunk)
                target.write_chunk(offset, chunk)
            if source_digest.hexdigest() != project.sha256.lower():
                raise StagingError("Source changed during staging.")

        # Verify the selected destination after either a fresh copy or reuse.
        readback_digest = hashlib.sha256()
        for offset in range(0, len(source_image), CHUNK_BYTES):
            expected_length = min(CHUNK_BYTES, len(source_image) - offset)
            chunk = target.read_chunk(offset, expected_length)
            if not isinstance(chunk, bytes) or len(chunk) != expected_length:
                raise StagingError("Staging target returned a short or invalid read-back.")
            readback_digest.update(chunk)
        if readback_digest.hexdigest() != project.sha256.lower():
            raise StagingError("Final execution target failed independent read-back verification.")
    except Exception:
        if write_started:
            try:
                abort_target()
            except Exception as cleanup_error:
                raise StagingError(
                    "Staging failed and the target abort could not be confirmed."
                ) from cleanup_error
        raise

    return VerifiedExecutionTarget(
        project_id=project.project_id,
        version=project.version,
        sha256=project.sha256.lower(),
        image_size_bytes=project.image_size_bytes,
        backend=plan.backend,
        target_id=plan.target_id,
    )
