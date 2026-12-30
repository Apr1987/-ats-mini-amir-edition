from __future__ import annotations

import hashlib
import json
import struct
import re
from collections.abc import Callable

from repository_transaction import RepositoryTransactionCoordinator
from verified_package import PackageIdentity, VerifiedPackageDescriptor


_MAGIC = b"AMIRBKP1"
_PREFIX = struct.Struct(">8sI")
_MAX_IMAGE_BYTES = 6 * 1024 * 1024
_MAX_HEADER_BYTES = 4096
_PROJECT_ID = re.compile(r"^[a-z0-9](?:[a-z0-9-]{0,29}[a-z0-9])$")
_HEX_SHA256 = re.compile(r"^[0-9a-fA-F]{64}$")


class BackupRestoreError(RuntimeError):
    """Raised when a backup cannot be safely exported or restored."""


def export_backup(
    project_id: str,
    package: VerifiedPackageDescriptor,
    image: bytes,
) -> bytes:
    """Create a portable host-side backup envelope from verified package bytes."""
    if not isinstance(package, VerifiedPackageDescriptor):
        raise BackupRestoreError("A verifier-issued package descriptor is required.")
    identity = package.identity
    if (
        not isinstance(project_id, str)
        or not _PROJECT_ID.fullmatch(project_id)
        or identity.project_id != project_id
    ):
        raise BackupRestoreError("Backup project ID does not match the verified package.")
    if (
        not isinstance(identity.version, str)
        or not identity.version
        or len(identity.version) > 24
        or type(identity.minimum_manager_protocol) is not int
        or not 0 <= identity.minimum_manager_protocol <= 65535
        or identity.board_variant not in {"ospi", "qspi"}
        or identity.image_format != "esp32-app-v1"
        or not isinstance(identity.sha256, str)
        or not _HEX_SHA256.fullmatch(identity.sha256)
    ):
        raise BackupRestoreError("Backup package identity metadata is invalid.")
    if (
        not isinstance(image, bytes)
        or len(image) < 4
        or len(image) > _MAX_IMAGE_BYTES
        or (len(image) & 3) != 0
    ):
        raise BackupRestoreError("Backup image size is invalid.")
    if len(image) != identity.image_size_bytes:
        raise BackupRestoreError("Backup image length does not match its manifest.")
    digest = hashlib.sha256(image).hexdigest()
    if digest != identity.sha256.lower():
        raise BackupRestoreError("Backup image digest does not match its manifest.")
    header = {
        "schema": 1,
        "project_id": identity.project_id,
        "version": identity.version,
        "board_variant": identity.board_variant,
        "image_size_bytes": identity.image_size_bytes,
        "sha256": digest,
        "image_format": identity.image_format,
        "minimum_manager_protocol": identity.minimum_manager_protocol,
    }
    encoded = json.dumps(header, sort_keys=True, separators=(",", ":")).encode("utf-8")
    if len(encoded) > _MAX_HEADER_BYTES:
        raise BackupRestoreError("Backup metadata exceeds the supported bound.")
    return _PREFIX.pack(_MAGIC, len(encoded)) + encoded + image


def restore_backup(
    backup: bytes,
    verifier: Callable[[PackageIdentity, bytes], VerifiedPackageDescriptor],
    repository: RepositoryTransactionCoordinator,
) :
    """Verify a backup anew before installation; never trust its embedded digest alone."""
    if not isinstance(backup, bytes) or len(backup) < _PREFIX.size:
        raise BackupRestoreError("Backup envelope is truncated.")
    magic, header_size = _PREFIX.unpack(backup[:_PREFIX.size])
    if magic != _MAGIC or not 1 <= header_size <= _MAX_HEADER_BYTES:
        raise BackupRestoreError("Backup format or metadata length is invalid.")
    image_start = _PREFIX.size + header_size
    if image_start > len(backup):
        raise BackupRestoreError("Backup metadata is truncated.")
    def reject_duplicate_keys(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("duplicate metadata key")
            result[key] = value
        return result

    try:
        raw = json.loads(
            backup[_PREFIX.size:image_start].decode("utf-8"),
            object_pairs_hook=reject_duplicate_keys,
        )
        expected_keys = {
            "schema", "project_id", "version", "board_variant",
            "image_size_bytes", "sha256", "image_format",
            "minimum_manager_protocol",
        }
        if not isinstance(raw, dict) or set(raw) != expected_keys:
            raise ValueError("unexpected metadata fields")
        if type(raw["schema"]) is not int or raw["schema"] != 1:
            raise ValueError("unsupported schema")
        if not isinstance(raw["project_id"], str) or not _PROJECT_ID.fullmatch(raw["project_id"]):
            raise ValueError("invalid project ID")
        if not isinstance(raw["version"], str) or not raw["version"] or len(raw["version"]) > 24:
            raise ValueError("invalid version")
        if raw["board_variant"] not in {"ospi", "qspi"}:
            raise ValueError("unsupported board variant")
        if (
            type(raw["image_size_bytes"]) is not int
            or not 4 <= raw["image_size_bytes"] <= _MAX_IMAGE_BYTES
            or (raw["image_size_bytes"] & 3) != 0
        ):
            raise ValueError("invalid or unaligned image size")
        if not isinstance(raw["sha256"], str) or not _HEX_SHA256.fullmatch(raw["sha256"]):
            raise ValueError("invalid SHA-256")
        if raw["image_format"] != "esp32-app-v1":
            raise ValueError("unsupported image format")
        if type(raw["minimum_manager_protocol"]) is not int or not 0 <= raw["minimum_manager_protocol"] <= 65535:
            raise ValueError("invalid manager protocol")
        identity = PackageIdentity(
            raw["project_id"], raw["version"], raw["board_variant"],
            raw["image_size_bytes"], raw["sha256"], raw["image_format"],
            raw["minimum_manager_protocol"],
        )
    except (UnicodeDecodeError, json.JSONDecodeError, KeyError, TypeError, ValueError) as exc:
        raise BackupRestoreError("Backup metadata is malformed or has an invalid image size.") from exc

    image = backup[image_start:]
    if len(image) != identity.image_size_bytes:
        raise BackupRestoreError("Backup image length does not match metadata.")
    if hashlib.sha256(image).hexdigest() != identity.sha256.lower():
        raise BackupRestoreError("Backup image digest verification failed.")

    if not callable(verifier):
        raise BackupRestoreError("A trusted package verifier is required.")
    if not isinstance(repository, RepositoryTransactionCoordinator):
        raise BackupRestoreError("A repository transaction coordinator is required.")

    # Treat verifier failures as an authentication failure at this boundary.
    # In particular, do not let an implementation exception be mistaken for a
    # successful restore or leak partially validated state into the repository.
    try:
        descriptor = verifier(identity, image)
    except Exception as exc:
        raise BackupRestoreError("Trusted verifier could not authenticate this backup.") from exc
    if not isinstance(descriptor, VerifiedPackageDescriptor) or descriptor.identity != identity:
        raise BackupRestoreError("Trusted verifier did not authenticate this exact backup.")

    # Repository transaction errors remain visible to callers: the coordinator
    # owns rollback/recovery semantics and must not be hidden by this envelope.
    return repository.install(descriptor, image)
