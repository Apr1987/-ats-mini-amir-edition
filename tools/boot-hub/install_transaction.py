from __future__ import annotations

from dataclasses import dataclass
from enum import Enum


class TransactionError(RuntimeError):
    pass


class InstallState(str, Enum):
    NEW = "new"
    DOWNLOADING = "downloading"
    DOWNLOADED = "downloaded"
    VERIFIED = "verified"
    WRITING = "writing"
    WRITTEN = "written"
    READBACK_VERIFIED = "readback_verified"
    REGISTRY_COMMITTED = "registry_committed"
    COMPLETE = "complete"
    FAILED = "failed"


@dataclass
class InstallTransaction:
    """Host-testable install protocol model. It performs no I/O or flash writes."""

    expected_size: int
    expected_sha256: str
    target_slot_id: str
    preserve_slot_id: str | None = None
    in_place: bool = False
    backup_verified: bool = False
    state: InstallState = InstallState.NEW
    downloaded_size: int = 0

    def _require(self, *states: InstallState) -> None:
        if self.state not in states:
            allowed = ", ".join(item.value for item in states)
            raise TransactionError(
                f"Invalid transaction transition from {self.state.value}; expected {allowed}."
            )

    def start_download(self) -> None:
        self._require(InstallState.NEW)
        if self.expected_size <= 0:
            raise TransactionError("Expected image size must be positive.")
        if self.in_place and not self.backup_verified:
            raise TransactionError("In-place update requires a verified backup before download.")
        if self.preserve_slot_id == self.target_slot_id:
            raise TransactionError("A side-by-side update cannot overwrite the preserved slot.")
        self.state = InstallState.DOWNLOADING

    def finish_download(self, downloaded_size: int) -> None:
        self._require(InstallState.DOWNLOADING)
        if downloaded_size != self.expected_size:
            self.state = InstallState.FAILED
            raise TransactionError(
                f"Downloaded size mismatch: expected {self.expected_size}, got {downloaded_size}."
            )
        self.downloaded_size = downloaded_size
        self.state = InstallState.DOWNLOADED

    def verify_package(
        self,
        *,
        sha256_matches: bool,
        signature_valid: bool,
        board_matches: bool,
        image_header_valid: bool,
    ) -> None:
        self._require(InstallState.DOWNLOADED)
        checks = {
            "SHA-256": sha256_matches,
            "signature": signature_valid,
            "board compatibility": board_matches,
            "ESP image header": image_header_valid,
        }
        failed = [name for name, passed in checks.items() if not passed]
        if failed:
            self.state = InstallState.FAILED
            raise TransactionError("Package verification failed: " + ", ".join(failed))
        self.state = InstallState.VERIFIED

    def begin_write(self) -> None:
        self._require(InstallState.VERIFIED)
        if self.in_place and not self.backup_verified:
            raise TransactionError("Refusing in-place write without a verified backup.")
        self.state = InstallState.WRITING

    def finish_write(self) -> None:
        self._require(InstallState.WRITING)
        self.state = InstallState.WRITTEN

    def verify_readback(self, *, matches_expected: bool) -> None:
        self._require(InstallState.WRITTEN)
        if not matches_expected:
            self.state = InstallState.FAILED
            raise TransactionError("Flash read-back verification failed.")
        self.state = InstallState.READBACK_VERIFIED

    def commit_registry(self) -> None:
        self._require(InstallState.READBACK_VERIFIED)
        self.state = InstallState.REGISTRY_COMMITTED

    def complete(self) -> None:
        self._require(InstallState.REGISTRY_COMMITTED)
        self.state = InstallState.COMPLETE

    def abort(self) -> None:
        if self.state in {InstallState.COMPLETE, InstallState.FAILED}:
            raise TransactionError(f"Cannot abort a transaction in state {self.state.value}.")
        self.state = InstallState.FAILED
