from __future__ import annotations

from dataclasses import dataclass
from enum import Enum


class ExecutionBackend(str, Enum):
    DIRECT = "direct"
    STAGED = "staged"


class ExecutionPolicyError(RuntimeError):
    pass


@dataclass(frozen=True)
class BackendCapabilities:
    direct_boot_supported: bool
    direct_target_id: str | None
    staged_boot_supported: bool
    staging_target_id: str | None


@dataclass(frozen=True)
class ProjectExecutionRequirements:
    project_id: str
    allows_direct: bool = True
    allows_staged: bool = True
    required_board_variant: str | None = None


@dataclass(frozen=True)
class ExecutionPlan:
    backend: ExecutionBackend
    target_id: str


def select_execution_backend(
    project: ProjectExecutionRequirements,
    capabilities: BackendCapabilities,
    *,
    prefer_direct: bool = True,
    available_staging_bytes: int | None = None,
    image_size_bytes: int | None = None,
) -> ExecutionPlan:
    """Choose only an explicitly supported backend; never weaken verification.

    Direct is preferred when requested and a concrete direct target exists.
    Staged is a safe fallback only when the project permits it and the staging
    target has enough reported capacity. This is a host policy model only.
    """
    if not isinstance(project, ProjectExecutionRequirements):
        raise ExecutionPolicyError("A valid project execution descriptor is required.")
    if not isinstance(capabilities, BackendCapabilities):
        raise ExecutionPolicyError("Backend capabilities are required.")
    if type(prefer_direct) is not bool:
        raise ExecutionPolicyError("prefer_direct must be an explicit boolean.")
    if project.required_board_variant not in {None, "ospi", "qspi"}:
        raise ExecutionPolicyError("Unsupported required board variant.")

    def direct() -> ExecutionPlan | None:
        if (
            project.allows_direct is True
            and capabilities.direct_boot_supported is True
            and isinstance(capabilities.direct_target_id, str)
            and capabilities.direct_target_id.strip()
        ):
            return ExecutionPlan(ExecutionBackend.DIRECT, capabilities.direct_target_id)
        return None

    def staged() -> ExecutionPlan | None:
        if not (
            project.allows_staged is True
            and capabilities.staged_boot_supported is True
            and isinstance(capabilities.staging_target_id, str)
            and capabilities.staging_target_id.strip()
        ):
            return None
        # Staged execution must never be selected on a capability flag alone:
        # both the exact image size and current contiguous capacity are required.
        if image_size_bytes is None or available_staging_bytes is None:
            return None
        if type(image_size_bytes) is not int or image_size_bytes <= 0:
            raise ExecutionPolicyError("Image size must be a positive integer.")
        if type(available_staging_bytes) is not int or available_staging_bytes < image_size_bytes:
            return None
        return ExecutionPlan(ExecutionBackend.STAGED, capabilities.staging_target_id)

    preferred, fallback = (direct, staged) if prefer_direct else (staged, direct)
    choice = preferred()
    if choice is not None:
        return choice
    choice = fallback()
    if choice is not None:
        return choice
    raise ExecutionPolicyError("No safe execution backend is available for this project.")
