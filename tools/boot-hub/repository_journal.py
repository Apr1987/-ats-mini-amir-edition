from __future__ import annotations

import json
import zlib
from dataclasses import asdict, dataclass
from enum import Enum
from typing import Any


class JournalError(RuntimeError):
    """Raised when a repository journal transition is unsafe."""


class JournalOperation(str, Enum):
    NONE = "none"
    INSTALL = "install"
    UPDATE = "update"
    UNINSTALL = "uninstall"


class JournalPhase(str, Enum):
    IDLE = "idle"
    PREPARED = "prepared"
    IMAGE_STAGED = "image_staged"
    REGISTRY_COMMITTED = "registry_committed"
    CLEANUP_COMPLETE = "cleanup_complete"


class RecoveryAction(str, Enum):
    NONE = "none"
    ABORT_NEW_KEEP_OLD = "abort_new_keep_old"
    FINISH_OLD_CLEANUP = "finish_old_cleanup"


@dataclass(frozen=True)
class RepositoryJournalRecord:
    schema_version: int = 1
    sequence: int = 0
    transaction_id: str = ""
    operation: JournalOperation = JournalOperation.NONE
    project_id: str = ""
    old_allocation_id: str = ""
    new_allocation_id: str = ""
    phase: JournalPhase = JournalPhase.IDLE

    def validate(self) -> None:
        if type(self.schema_version) is not int or self.schema_version != 1:
            raise JournalError("Unsupported journal schema.")
        if type(self.sequence) is not int or not 0 <= self.sequence < (1 << 64):
            raise JournalError("Invalid journal sequence.")
        if not isinstance(self.operation, JournalOperation):
            raise JournalError("Invalid journal operation.")
        if not isinstance(self.phase, JournalPhase):
            raise JournalError("Invalid journal phase.")
        for value in (self.transaction_id, self.project_id,
                      self.old_allocation_id, self.new_allocation_id):
            if not isinstance(value, str):
                raise JournalError("Journal identifiers must be strings.")
        if self.phase is JournalPhase.IDLE:
            if self.operation is not JournalOperation.NONE:
                raise JournalError("Idle journal cannot describe an operation.")
            return
        if not self.transaction_id or not self.project_id:
            raise JournalError("Active journal requires transaction and project IDs.")
        if self.operation is JournalOperation.NONE:
            raise JournalError("Active journal requires an operation.")
        if self.operation is JournalOperation.INSTALL and self.old_allocation_id:
            raise JournalError("Install cannot reference an old allocation.")
        if self.operation in {JournalOperation.UPDATE, JournalOperation.UNINSTALL}:
            if not self.old_allocation_id:
                raise JournalError("Update and uninstall require an old allocation.")
        if self.operation is JournalOperation.UNINSTALL and self.new_allocation_id:
            raise JournalError("Uninstall cannot reference a new allocation.")
        if self.operation in {JournalOperation.INSTALL, JournalOperation.UPDATE}:
            if not self.new_allocation_id:
                raise JournalError("Install and update require a new allocation.")


def _payload(record: RepositoryJournalRecord) -> dict[str, Any]:
    return {
        **asdict(record),
        "operation": record.operation.value,
        "phase": record.phase.value,
    }


def encode_journal_record(record: RepositoryJournalRecord) -> dict[str, Any]:
    record.validate()
    payload = _payload(record)
    canonical = json.dumps(payload, sort_keys=True, separators=(",", ":")).encode("utf-8")
    return {"payload": payload, "crc32": zlib.crc32(canonical) & 0xFFFFFFFF}


def decode_journal_record(envelope: Any) -> RepositoryJournalRecord | None:
    if not isinstance(envelope, dict):
        return None
    payload, crc = envelope.get("payload"), envelope.get("crc32")
    if not isinstance(payload, dict) or type(crc) is not int:
        return None
    expected = {
        "schema_version", "sequence", "transaction_id", "operation",
        "project_id", "old_allocation_id", "new_allocation_id", "phase",
    }
    if set(payload) != expected:
        return None
    try:
        values = dict(payload)
        values["operation"] = JournalOperation(values["operation"])
        values["phase"] = JournalPhase(values["phase"])
        record = RepositoryJournalRecord(**values)
        record.validate()
        canonical = json.dumps(_payload(record), sort_keys=True, separators=(",", ":")).encode("utf-8")
        if (zlib.crc32(canonical) & 0xFFFFFFFF) != crc:
            return None
        return record
    except (TypeError, ValueError, JournalError):
        return None


class RedundantRepositoryJournal:
    """Host model of two-copy metadata; no flash or filesystem I/O is performed."""

    _NEXT = {
        JournalPhase.IDLE: {JournalPhase.PREPARED},
        JournalPhase.PREPARED: {JournalPhase.IMAGE_STAGED, JournalPhase.REGISTRY_COMMITTED},
        JournalPhase.IMAGE_STAGED: {JournalPhase.REGISTRY_COMMITTED},
        JournalPhase.REGISTRY_COMMITTED: {JournalPhase.CLEANUP_COMPLETE},
        JournalPhase.CLEANUP_COMPLETE: set(),
    }

    def __init__(self, copies: list[Any] | None = None):
        self.copies = list(copies) if copies is not None else [None, None]
        if len(self.copies) != 2:
            raise JournalError("Exactly two journal copies are required.")

    def load(self) -> tuple[RepositoryJournalRecord, int] | None:
        valid = [(decode_journal_record(item), index) for index, item in enumerate(self.copies)]
        valid = [(record, index) for record, index in valid if record is not None]
        if not valid:
            return None
        if len(valid) == 1:
            return valid[0]
        first, second = valid
        if first[0].sequence == second[0].sequence:
            return first if first[0] == second[0] else None
        delta = (first[0].sequence - second[0].sequence) & ((1 << 64) - 1)
        if delta == (1 << 63):
            return None
        return first if delta < (1 << 63) else second

    def initialize(self) -> RepositoryJournalRecord:
        if self.copies != [None, None]:
            raise JournalError("Journal is not blank; recovery is required before initialization.")
        initial = RepositoryJournalRecord()
        self.copies[0] = encode_journal_record(initial)
        if decode_journal_record(self.copies[0]) != initial:
            raise JournalError("Initial journal verification failed.")
        return initial

    def begin(
        self, transaction_id: str, operation: JournalOperation, project_id: str,
        *, old_allocation_id: str = "", new_allocation_id: str = "",
    ) -> RepositoryJournalRecord:
        current = self._current()
        record = RepositoryJournalRecord(
            sequence=current.sequence,
            transaction_id=transaction_id,
            operation=operation,
            project_id=project_id,
            old_allocation_id=old_allocation_id,
            new_allocation_id=new_allocation_id,
            phase=JournalPhase.PREPARED,
        )
        return self._commit(record, allow_new_transaction=True)

    def advance(
        self, phase: JournalPhase, *, simulate_torn_write: bool = False
    ) -> RepositoryJournalRecord:
        current = self._current()
        record = RepositoryJournalRecord(
            sequence=current.sequence,
            transaction_id=current.transaction_id,
            operation=current.operation,
            project_id=current.project_id,
            old_allocation_id=current.old_allocation_id,
            new_allocation_id=current.new_allocation_id,
            phase=phase,
        )
        if phase is JournalPhase.PREPARED:
            raise JournalError("Start a new transaction with begin(), not advance().")
        return self._commit(record, simulate_torn_write=simulate_torn_write)

    def recovery_action(self) -> RecoveryAction:
        current = self._current()
        if current.phase in {JournalPhase.IDLE, JournalPhase.CLEANUP_COMPLETE}:
            return RecoveryAction.NONE
        if current.phase in {JournalPhase.PREPARED, JournalPhase.IMAGE_STAGED}:
            return RecoveryAction.ABORT_NEW_KEEP_OLD
        return RecoveryAction.FINISH_OLD_CLEANUP

    def _current(self) -> RepositoryJournalRecord:
        loaded = self.load()
        if loaded is None:
            raise JournalError("Journal is uninitialized or both copies are invalid.")
        return loaded[0]

    def _commit(
        self, candidate: RepositoryJournalRecord, *, simulate_torn_write: bool = False,
        allow_new_transaction: bool = False,
    ) -> RepositoryJournalRecord:
        current = self._current()
        if current.sequence >= (1 << 64) - 1:
            raise JournalError("Journal sequence exhausted.")
        new_transaction = (
            allow_new_transaction
            and current.phase in {JournalPhase.IDLE, JournalPhase.CLEANUP_COMPLETE}
            and candidate.phase is JournalPhase.PREPARED
        )
        if not new_transaction and current.phase not in {JournalPhase.IDLE, JournalPhase.CLEANUP_COMPLETE}:
            if (
                candidate.transaction_id != current.transaction_id
                or candidate.operation is not current.operation
                or candidate.project_id != current.project_id
                or candidate.old_allocation_id != current.old_allocation_id
                or candidate.new_allocation_id != current.new_allocation_id
            ):
                raise JournalError("Active transaction identity cannot change.")
        if (
            current.phase is JournalPhase.PREPARED
            and candidate.phase is JournalPhase.REGISTRY_COMMITTED
            and current.operation is not JournalOperation.UNINSTALL
        ):
            raise JournalError("Illegal journal phase transition.")
        if current.phase is JournalPhase.PREPARED and candidate.phase is JournalPhase.IMAGE_STAGED:
            if current.operation is JournalOperation.UNINSTALL:
                raise JournalError("Uninstall has no image staging phase.")
        if not new_transaction and candidate.phase not in self._NEXT[current.phase]:
            raise JournalError("Illegal journal phase transition.")
        candidate = RepositoryJournalRecord(
            schema_version=1,
            sequence=current.sequence + 1,
            transaction_id=candidate.transaction_id,
            operation=candidate.operation,
            project_id=candidate.project_id,
            old_allocation_id=candidate.old_allocation_id,
            new_allocation_id=candidate.new_allocation_id,
            phase=candidate.phase,
        )
        candidate.validate()
        loaded = self.load()
        target = 1 - loaded[1]
        envelope = encode_journal_record(candidate)
        if simulate_torn_write:
            self.copies[target] = {"payload": envelope["payload"], "crc32": 0}
            raise JournalError("Simulated interrupted journal write.")
        self.copies[target] = envelope
        if decode_journal_record(self.copies[target]) != candidate:
            raise JournalError("Journal read-back verification failed.")
        return candidate
