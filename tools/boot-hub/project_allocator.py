from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Iterable, Literal


class InstallPlanningError(ValueError):
    pass


@dataclass(frozen=True)
class AppSlot:
    slot_id: str
    partition_label: str
    offset: int
    capacity_bytes: int
    board_variant: Literal["ospi", "qspi"]
    state: Literal["empty", "installed", "pending", "unhealthy", "invalid"]
    install_id: str | None = None
    project_id: str | None = None


@dataclass(frozen=True)
class ProjectPackage:
    project_id: str
    version: str
    board_variant: Literal["ospi", "qspi"]
    image_size_bytes: int
    sha256: str
    signature_verified: bool
    image_format: str
    minimum_manager_protocol: int


@dataclass(frozen=True)
class InstallPlan:
    operation: Literal["install", "update", "in-place-update"]
    target_slot_id: str
    target_partition_label: str
    preserve_install_id: str | None
    requires_explicit_confirmation: bool
    requires_verified_backup: bool
    reason: str


def _validate_package(package: ProjectPackage, board_variant: str, manager_protocol: int) -> None:
    if package.board_variant != board_variant:
        raise InstallPlanningError(
            f"Board mismatch: package is {package.board_variant}, device is {board_variant}."
        )
    if package.image_size_bytes <= 0:
        raise InstallPlanningError("Package image size must be positive.")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", package.sha256):
        raise InstallPlanningError("Package SHA-256 must contain exactly 64 hexadecimal characters.")
    if not package.signature_verified:
        raise InstallPlanningError("Package signature has not been verified.")
    if package.image_format != "esp32-app-v1":
        raise InstallPlanningError(f"Unsupported image format: {package.image_format}.")
    if package.minimum_manager_protocol > manager_protocol:
        raise InstallPlanningError("Package requires a newer BOOT HUB installer protocol.")


def plan_install(
    slots: Iterable[AppSlot],
    package: ProjectPackage,
    *,
    board_variant: Literal["ospi", "qspi"],
    manager_protocol: int,
    current_install_id: str | None = None,
    allow_in_place_update: bool = False,
) -> InstallPlan:
    """Create a safe install plan; this function never writes flash."""
    _validate_package(package, board_variant, manager_protocol)
    slot_list = list(slots)

    current_slot = None
    if current_install_id is not None:
        matches = [slot for slot in slot_list if slot.install_id == current_install_id]
        if len(matches) != 1:
            raise InstallPlanningError("Current installation must resolve to exactly one registered slot.")
        current_slot = matches[0]
        if current_slot.state not in {"installed", "pending", "unhealthy"}:
            raise InstallPlanningError("Current installation is not in an updatable state.")
        if current_slot.board_variant != board_variant:
            raise InstallPlanningError("Current installation belongs to a different board profile.")

    candidates = [
        slot for slot in slot_list
        if slot.state == "empty"
        and slot.board_variant == board_variant
        and slot.capacity_bytes >= package.image_size_bytes
    ]
    candidates.sort(key=lambda slot: (slot.capacity_bytes, slot.offset, slot.slot_id))

    if candidates:
        target = candidates[0]
        is_update = current_slot is not None
        return InstallPlan(
            operation="update" if is_update else "install",
            target_slot_id=target.slot_id,
            target_partition_label=target.partition_label,
            preserve_install_id=current_install_id,
            requires_explicit_confirmation=False,
            requires_verified_backup=False,
            reason=(
                "Write the verified package to the smallest compatible empty slot; "
                "keep the existing installation untouched until the new image passes validation."
                if is_update else
                "Write the verified package to the smallest compatible empty slot."
            ),
        )

    if current_slot is not None and current_slot.capacity_bytes >= package.image_size_bytes:
        if not allow_in_place_update:
            raise InstallPlanningError(
                "No spare compatible slot exists. A side-by-side update is unavailable; "
                "an in-place update requires a verified backup and explicit confirmation."
            )
        return InstallPlan(
            operation="in-place-update",
            target_slot_id=current_slot.slot_id,
            target_partition_label=current_slot.partition_label,
            preserve_install_id=None,
            requires_explicit_confirmation=True,
            requires_verified_backup=True,
            reason=(
                "Destructive in-place update: the old image cannot be preserved in another slot. "
                "Require a verified full backup and explicit user confirmation before writing."
            ),
        )

    raise InstallPlanningError("No compatible empty app slot has enough capacity for this package.")
