from __future__ import annotations

import json
import re
import zlib
from dataclasses import asdict, dataclass, replace
from typing import Any


SCHEMA_VERSION = 1
FAULT_RESET_REASONS = {"watchdog", "panic"}
MAX_SEQUENCE = (1 << 64) - 1
MAX_FAULTS = (1 << 32) - 1
_PROJECT_ID = re.compile(r"^[a-z0-9][a-z0-9-]{1,30}$")


class BootControlError(RuntimeError):
    pass


@dataclass(frozen=True)
class BootRecord:
    schema_version: int = SCHEMA_VERSION
    sequence: int = 0
    preferred_project_id: str | None = None
    last_known_good_project_id: str | None = None
    launch_request_project_id: str | None = None
    running_project_id: str | None = None
    consecutive_faults: int = 0
    fault_project_id: str | None = None
    unhealthy_project_id: str | None = None


@dataclass(frozen=True)
class BootDecision:
    target: str
    project_id: str | None
    reason: str


def _canonical_payload(record: BootRecord) -> bytes:
    return json.dumps(
        asdict(record), sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")


def encode_record(record: BootRecord) -> dict[str, Any]:
    if not isinstance(record, BootRecord):
        raise BootControlError("A valid boot record is required.")
    payload = asdict(record)
    crc = zlib.crc32(_canonical_payload(record)) & 0xFFFFFFFF
    envelope = {"payload": payload, "crc32": crc}
    if decode_record(envelope) != record:
        raise BootControlError("Boot record fields violate the persistent wire format.")
    return envelope


def decode_record(envelope: Any) -> BootRecord | None:
    if not isinstance(envelope, dict):
        return None
    payload = envelope.get("payload")
    crc = envelope.get("crc32")
    if not isinstance(payload, dict) or type(crc) is not int or not 0 <= crc <= 0xFFFFFFFF:
        return None
    if set(payload) != set(BootRecord.__dataclass_fields__):
        return None
    try:
        record = BootRecord(**payload)
    except (TypeError, ValueError):
        return None
    optional_ids = (
        record.preferred_project_id,
        record.last_known_good_project_id,
        record.launch_request_project_id,
        record.running_project_id,
        record.fault_project_id,
        record.unhealthy_project_id,
    )
    if any(value is not None and (not isinstance(value, str) or not _PROJECT_ID.fullmatch(value)) for value in optional_ids):
        return None
    if not isinstance(record.schema_version, int) or isinstance(record.schema_version, bool):
        return None
    if not isinstance(record.sequence, int) or isinstance(record.sequence, bool):
        return None
    if not isinstance(record.consecutive_faults, int) or isinstance(record.consecutive_faults, bool):
        return None
    if record.schema_version != SCHEMA_VERSION:
        return None
    if not 0 <= record.sequence <= MAX_SEQUENCE:
        return None
    if not 0 <= record.consecutive_faults <= MAX_FAULTS:
        return None
    if (zlib.crc32(_canonical_payload(record)) & 0xFFFFFFFF) != crc:
        return None
    return record


def _sequence_order(a: BootRecord, b: BootRecord) -> int | None:
    """Return 1 if a is newer, -1 if b is newer, 0 if equal, None if ambiguous."""
    delta = (a.sequence - b.sequence) & MAX_SEQUENCE
    if delta == 0:
        return 0
    if delta == (1 << 63):
        return None
    return 1 if delta < (1 << 63) else -1


class RedundantBootStore:
    """Two-copy host model. Replace with NVS/raw-flash backend on target hardware."""

    def __init__(self, copies: list[Any] | None = None):
        self.copies = list(copies) if copies is not None else [None, None]
        if len(self.copies) != 2:
            raise BootControlError("Exactly two redundant record copies are required.")

    def load(self) -> tuple[BootRecord, int] | None:
        valid = [(decode_record(item), index) for index, item in enumerate(self.copies)]
        valid = [(record, index) for record, index in valid if record is not None]
        if not valid:
            return None
        if len(valid) == 1:
            return valid[0]
        first, second = valid
        order = _sequence_order(first[0], second[0])
        if order is None:
            # Half-range ordering is undefined; do not guess which record wins.
            return None
        if order == 0:
            # Identical sequence numbers are acceptable only for identical records.
            return first if first[0] == second[0] else None
        return first if order > 0 else second

    def commit(self, record: BootRecord, *, simulate_torn_write: bool = False) -> BootRecord:
        current = self.load()
        if current is None:
            raise BootControlError("No valid boot record; initialize or recover before committing.")
        current_index = current[1]
        current_record = current[0]
        if current_record.sequence == MAX_SEQUENCE:
            raise BootControlError("Sequence exhausted; maintenance migration is required.")
        next_record = replace(record, schema_version=SCHEMA_VERSION, sequence=current_record.sequence + 1)
        target_index = 1 - current_index
        envelope = encode_record(next_record)
        if simulate_torn_write:
            self.copies[target_index] = {"payload": envelope["payload"], "crc32": 0}
            raise BootControlError("Simulated interrupted metadata write.")
        self.copies[target_index] = envelope
        verified = decode_record(self.copies[target_index])
        if verified != next_record:
            raise BootControlError("Boot record read-back verification failed.")
        return next_record

    def initialize(self) -> BootRecord:
        if self.copies != [None, None]:
            raise BootControlError("Boot store is not blank; recovery is required before initialization.")
        initial = BootRecord()
        self.copies[0] = encode_record(initial)
        if decode_record(self.copies[0]) != initial:
            raise BootControlError("Initial boot record verification failed.")
        return initial

    def request_launch(self, project_id: str) -> BootRecord:
        if not isinstance(project_id, str) or not _PROJECT_ID.fullmatch(project_id):
            raise BootControlError("Project ID is invalid or exceeds the boot journal project ID limit.")
        current = self.load()
        if current is None:
            raise BootControlError("No valid boot record; manager recovery is required.")
        previous_fault_project = current[0].fault_project_id
        record = replace(
            current[0],
            launch_request_project_id=project_id,
            consecutive_faults=current[0].consecutive_faults if previous_fault_project in (None, project_id) else 0,
            fault_project_id=project_id,
            unhealthy_project_id=None,
        )
        return self.commit(record)

    def decide_boot(self, installed_project_ids: set[str]) -> BootDecision:
        current = self.load()
        if current is None:
            return BootDecision("manager", None, "no-valid-boot-record")
        record, _ = current
        requested = record.launch_request_project_id
        if requested is None:
            return BootDecision("manager", None, "no-one-shot-launch-request")
        if requested not in installed_project_ids:
            self.commit(replace(record, launch_request_project_id=None))
            return BootDecision("manager", None, "requested-project-not-installed")
        consumed = replace(
            record,
            launch_request_project_id=None,
            running_project_id=requested,
        )
        self.commit(consumed)
        return BootDecision("project", requested, "one-shot-request-consumed")

    def reconcile_previous_run(
        self,
        *,
        reset_reason: str,
        cooperative_boot_ok: bool = False,
        fault_threshold: int = 2,
    ) -> BootRecord | None:
        if not isinstance(fault_threshold, int) or isinstance(fault_threshold, bool) or fault_threshold < 1:
            raise BootControlError("Fault threshold must be a positive integer.")
        current = self.load()
        if current is None:
            return None
        record, _ = current
        running = record.running_project_id
        if running is None:
            return record

        if cooperative_boot_ok:
            updated = replace(
                record,
                running_project_id=None,
                last_known_good_project_id=running,
                consecutive_faults=0,
                fault_project_id=None,
                unhealthy_project_id=None,
            )
        elif reset_reason in FAULT_RESET_REASONS:
            faults = (record.consecutive_faults if record.fault_project_id == running else 0) + 1
            updated = replace(
                record,
                running_project_id=None,
                consecutive_faults=faults,
                fault_project_id=running,
                unhealthy_project_id=running if faults >= fault_threshold else None,
            )
        else:
            # Power loss, external reset, and software reset are ambiguous.
            # Do not falsely label an unmodified third-party project unhealthy.
            updated = replace(record, running_project_id=None)
        return self.commit(updated)

    def set_preferred(self, project_id: str | None) -> BootRecord:
        if project_id is not None and (
            not isinstance(project_id, str) or not _PROJECT_ID.fullmatch(project_id)
        ):
            raise BootControlError("Preferred project ID is invalid or exceeds the device registry limit.")
        current = self.load()
        if current is None:
            raise BootControlError("No valid boot record.")
        return self.commit(replace(current[0], preferred_project_id=project_id))
