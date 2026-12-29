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
        self, request: LaunchRequest, *, target_verified: bool
    ) -> BootRecord:
        """Persist one-shot intent only after the final execution target is verified."""
        if not isinstance(request, LaunchRequest):
            raise LaunchPlanningError("A prepared launch request is required.")
        if type(target_verified) is not bool or not target_verified:
            raise LaunchPlanningError("Execution target must be independently verified before handoff.")
        current = self._registry.get_project(request.project.project_id)
        if current != request.project or current.status is not ProjectStatus.INSTALLED:
            raise LaunchPlanningError("Installed project changed after launch planning; prepare again.")
        try:
            return self._boot_store.request_launch(request.project.project_id)
        except BootControlError as exc:
            raise LaunchPlanningError(str(exc)) from exc
