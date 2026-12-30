from __future__ import annotations

from dataclasses import dataclass

from boot_control import BootControlError, BootRecord, RedundantBootStore
from execution_backend import (
    BackendCapabilities,
    ExecutionPlan,
    ExecutionPolicyError,
    ProjectExecutionRequirements,
    select_execution_backend,
)
from project_registry import InstalledProject, ProjectStatus, RedundantProjectRegistry
from staged_execution import VerifiedExecutionTarget


class LaunchPlanningError(RuntimeError):
    """Raised when a project cannot be safely prepared for launch."""


@dataclass(frozen=True)
class LaunchRequest:
    project: InstalledProject
    execution: ExecutionPlan


class LaunchCoordinator:
    """Host-side bridge from installed-project registry to one-shot boot intent."""

    def __init__(
        self,
        registry: RedundantProjectRegistry,
        boot_store: RedundantBootStore,
    ) -> None:
        if not isinstance(registry, RedundantProjectRegistry):
            raise TypeError("A project registry is required.")
        if not isinstance(boot_store, RedundantBootStore):
            raise TypeError("A boot-control store is required.")
        if registry.load() is None or boot_store.load() is None:
            raise LaunchPlanningError("Both registries must be initialized or recovered.")
        self._registry = registry
        self._boot_store = boot_store

    def prepare_launch(
        self,
        project_id: str,
        capabilities: BackendCapabilities,
        *,
        board_variant: str,
        prefer_direct: bool = False,
        available_staging_bytes: int | None = None,
    ) -> LaunchRequest:
        project = self._registry.get_project(project_id)
        if project is None:
            raise LaunchPlanningError("Project is not installed.")
        if project.status is not ProjectStatus.INSTALLED:
            raise LaunchPlanningError("Project is not enabled for launch.")
        if board_variant != project.board_variant:
            raise LaunchPlanningError("Installed project targets a different board variant.")

        requirements = ProjectExecutionRequirements(
            project_id=project.project_id,
            allows_direct=True,
            allows_staged=True,
            required_board_variant=project.board_variant,
        )
        try:
            plan = select_execution_backend(
                requirements,
                capabilities,
                prefer_direct=prefer_direct,
                available_staging_bytes=available_staging_bytes,
                image_size_bytes=(
                    project.image_size_bytes
                    if capabilities.staged_boot_supported
                    else None
                ),
            )
        except (ValueError, BootControlError, ExecutionPolicyError) as exc:
            raise LaunchPlanningError(str(exc)) from exc
        return LaunchRequest(project, plan)

    def commit_launch(
        self, request: LaunchRequest, *, verified_target: VerifiedExecutionTarget
    ) -> BootRecord:
        """Persist intent only for a read-back-verified target matching this plan."""
        if not isinstance(request, LaunchRequest):
            raise LaunchPlanningError("A prepared launch request is required.")
        if not isinstance(verified_target, VerifiedExecutionTarget):
            raise LaunchPlanningError("An independently verified execution-target receipt is required.")
        expected = request.project
        if (
            verified_target.project_id != expected.project_id
            or verified_target.version != expected.version
            or verified_target.sha256 != expected.sha256.lower()
            or verified_target.image_size_bytes != expected.image_size_bytes
            or verified_target.backend is not request.execution.backend
            or verified_target.target_id != request.execution.target_id
        ):
            raise LaunchPlanningError("Verified target identity does not match the prepared project and execution plan.")
        current = self._registry.get_project(request.project.project_id)
        if current != request.project or current.status is not ProjectStatus.INSTALLED:
            raise LaunchPlanningError("Installed project changed after launch planning; prepare again.")
        try:
            return self._boot_store.request_launch(request.project.project_id)
        except BootControlError as exc:
            raise LaunchPlanningError(str(exc)) from exc
