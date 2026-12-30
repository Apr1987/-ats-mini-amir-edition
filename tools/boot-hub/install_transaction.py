from __future__ import annotations

from dataclasses import dataclass
from enum import Enum
import re

from verified_package import AuthenticatedPackageManifest, VerifiedPackageDescriptor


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
    """Host-testable install protocol model. It performs no I/O or flash writes.

    The signed manifest and downloaded package have distinct receipt scopes. Hash,
    board and image-header checks remain adapter results; this model performs no crypto,
    image parsing, I/O, persistence or flash writes.
    """

    expected_size: int
    expected_sha256: str
    target_slot_id: str
    expected_manifest: AuthenticatedPackageManifest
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
        if not isinstance(self.expected_manifest, AuthenticatedPackageManifest):
            raise TransactionError("An authenticated signed package manifest is required.")
        if type(self.expected_size) is not int or self.expected_size <= 0:
            raise TransactionError("Expected image size must be a positive integer.")
        if self.expected_size != self.expected_manifest.identity.image_size_bytes:
            raise TransactionError("Expected size does not match the authenticated manifest identity.")
        if not isinstance(self.target_slot_id, str) or not self.target_slot_id.strip():
            raise TransactionError("Target slot ID must not be empty.")
        if (
            not isinstance(self.expected_sha256, str)
            or not re.fullmatch(r"[0-9a-fA-F]{64}", self.expected_sha256)
        ):
            raise TransactionError("Expected SHA-256 must contain exactly 64 hexadecimal characters.")
        if self.expected_sha256.lower() != self.expected_manifest.identity.sha256.lower():
            raise TransactionError("Expected digest does not match the authenticated manifest identity.")
        if type(self.in_place) is not bool or type(self.backup_verified) is not bool:
            raise TransactionError("In-place and backup status must be explicit booleans.")
        if self.preserve_slot_id is not None:
            if not isinstance(self.preserve_slot_id, str) or not self.preserve_slot_id.strip():
                raise TransactionError("Preserved slot ID must not be empty.")
        if self.in_place and self.preserve_slot_id is not None:
            raise TransactionError("An in-place update cannot claim to preserve another slot.")
        if self.in_place and not self.backup_verified:
            raise TransactionError("In-place update requires a verified backup before download.")
        if not self.in_place and self.preserve_slot_id == self.target_slot_id:
            raise TransactionError("A side-by-side update cannot overwrite the preserved slot.")
        self.state = InstallState.DOWNLOADING

    def finish_download(self, downloaded_size: int) -> None:
        self._require(InstallState.DOWNLOADING)
        if type(downloaded_size) is not int or downloaded_size != self.expected_size:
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
        board_matches: bool,
        image_header_valid: bool,
        verified_package: VerifiedPackageDescriptor | None,
    ) -> None:
        self._require(InstallState.DOWNLOADED)
        if not isinstance(verified_package, VerifiedPackageDescriptor):
            self.state = InstallState.FAILED
            raise TransactionError("A verifier-issued package descriptor is required after download.")
        if verified_package.identity != self.expected_manifest.identity:
            self.state = InstallState.FAILED
            raise TransactionError("Verified package identity differs from the signed manifest.")
        checks = {
            "SHA-256": sha256_matches,
            "board compatibility": board_matches,
            "ESP image header": image_header_valid,
        }
        invalid = [name for name, passed in checks.items() if type(passed) is not bool]
        if invalid:
            self.state = InstallState.FAILED
            raise TransactionError(
                "Package verification results must be explicit booleans: " + ", ".join(invalid)
            )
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
        if type(matches_expected) is not bool:
            self.state = InstallState.FAILED
            raise TransactionError("Flash read-back result must be an explicit boolean.")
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
