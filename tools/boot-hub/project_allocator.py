from __future__ import annotations

from dataclasses import dataclass
import re
from typing import Iterable, Literal

from verified_package import VerifiedPackageDescriptor


_PROJECT_ID = re.compile(r"^[a-z0-9][a-z0-9-]{1,30}$")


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


ProjectPackage = VerifiedPackageDescriptor

@dataclass(frozen=True)
class InstallPlan:
    operation: Literal["install", "update", "in-place-update"]
    target_slot_id: str
    target_partition_label: str
    preserve_install_id: str | None
    requires_explicit_confirmation: bool
    requires_verified_backup: bool
    reason: str


def _validate_package(
    package: ProjectPackage,
    board_variant: str,
    manager_protocol: int,
) -> None:
    if not isinstance(package, VerifiedPackageDescriptor):
        raise InstallPlanningError(
            "A verifier-bound immutable package descriptor is required."
        )
    identity = package.identity
    if not isinstance(board_variant, str) or board_variant not in {"ospi", "qspi"}:
        raise InstallPlanningError("Unsupported device board variant.")
    if type(manager_protocol) is not int or not 0 <= manager_protocol <= 65535:
        raise InstallPlanningError("Manager protocol must be a non-negative integer.")
    if identity.board_variant != board_variant:
        raise InstallPlanningError(
            f"Board mismatch: package is {identity.board_variant}, device is {board_variant}."
        )
    if identity.minimum_manager_protocol > manager_protocol:
        raise InstallPlanningError("Package requires a newer BOOT HUB installer protocol.")


def _validate_slots(slots: list[AppSlot]) -> None:
    slot_ids: dict[str, set[str]] = {"ospi": set(), "qspi": set()}
    labels: dict[str, set[str]] = {"ospi": set(), "qspi": set()}
    install_ids: set[str] = set()
    ranges: dict[str, list[tuple[int, int, str]]] = {"ospi": [], "qspi": []}

    for slot in slots:
        if not isinstance(slot.board_variant, str) or slot.board_variant not in ranges:
            raise InstallPlanningError(f"Unsupported board variant on slot {slot.slot_id}.")
        if not isinstance(slot.slot_id, str) or not slot.slot_id.strip():
            raise InstallPlanningError("Every app slot must have a non-empty ID.")
        if not isinstance(slot.partition_label, str) or not slot.partition_label.strip():
            raise InstallPlanningError("Every app slot must have a non-empty partition label.")
        if slot.slot_id in slot_ids[slot.board_variant]:
            raise InstallPlanningError(f"Duplicate app slot ID: {slot.slot_id}.")
        if slot.partition_label in labels[slot.board_variant]:
            raise InstallPlanningError(f"Duplicate app partition label: {slot.partition_label}.")
        slot_ids[slot.board_variant].add(slot.slot_id)
        labels[slot.board_variant].add(slot.partition_label)
        if (
            type(slot.offset) is not int or slot.offset < 0x10000
            or slot.offset % 0x10000 != 0
        ):
            raise InstallPlanningError(
                f"Invalid or unaligned app partition offset on slot {slot.slot_id}."
            )
        if (
            type(slot.capacity_bytes) is not int or slot.capacity_bytes <= 0
            or slot.capacity_bytes % 0x1000 != 0
        ):
            raise InstallPlanningError(
                f"Invalid or unaligned app partition capacity on slot {slot.slot_id}."
            )
        # ESP-IDF partition offsets and sizes are 32-bit values. Python integers
        # do not overflow, so explicitly reject ranges that cannot be represented
        # by the device-side partition geometry before doing overlap arithmetic.
        if slot.offset + slot.capacity_bytes > 0x1_0000_0000:
            raise InstallPlanningError(
                f"App partition range exceeds the 32-bit address space on slot {slot.slot_id}."
            )
        if slot.state not in {"empty", "installed", "pending", "unhealthy", "invalid"}:
            raise InstallPlanningError(f"Invalid state on slot {slot.slot_id}.")
        if slot.state == "empty":
            if slot.install_id is not None or slot.project_id is not None:
                raise InstallPlanningError(
                    f"Empty slot {slot.slot_id} cannot retain an installation identity."
                )
        else:
            if slot.install_id is None or slot.project_id is None:
                raise InstallPlanningError(
                    f"Non-empty slot {slot.slot_id} requires installation and project identities."
                )
            if not isinstance(slot.project_id, str) or not _PROJECT_ID.fullmatch(slot.project_id):
                raise InstallPlanningError(
                    f"Invalid project ID on slot {slot.slot_id}."
                )

        if slot.install_id is not None:
            if not isinstance(slot.install_id, str) or not slot.install_id.strip():
                raise InstallPlanningError(f"Invalid installation ID on slot {slot.slot_id}.")
            if slot.install_id in install_ids:
                raise InstallPlanningError(f"Duplicate installation ID: {slot.install_id}.")
            install_ids.add(slot.install_id)

        ranges[slot.board_variant].append(
            (slot.offset, slot.offset + slot.capacity_bytes, slot.slot_id)
        )

    for variant, slot_ranges in ranges.items():
        slot_ranges.sort()
        for previous, current in zip(slot_ranges, slot_ranges[1:]):
            if current[0] < previous[1]:
                raise InstallPlanningError(
                    f"App slots {previous[2]} and {current[2]} overlap in the {variant} layout."
                )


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
    if type(allow_in_place_update) is not bool:
        raise InstallPlanningError("In-place update permission must be an explicit boolean.")
    if current_install_id is not None and (
        not isinstance(current_install_id, str) or not current_install_id.strip()
    ):
        raise InstallPlanningError("Current installation ID must not be empty.")
    slot_list = list(slots)
    _validate_slots(slot_list)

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
        if current_slot.project_id != package.identity.project_id:
            raise InstallPlanningError("Current installation belongs to a different project.")

    candidates = [
        slot for slot in slot_list
        if slot.state == "empty"
        and slot.board_variant == board_variant
        and slot.capacity_bytes >= package.identity.image_size_bytes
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

    if current_slot is not None and current_slot.capacity_bytes >= package.identity.image_size_bytes:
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
