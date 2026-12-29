from __future__ import annotations

import hashlib
import json
import struct
from collections.abc import Callable

from repository_transaction import RepositoryTransactionCoordinator
from verified_package import PackageIdentity, VerifiedPackageDescriptor


_MAGIC = b"AMIRBKP1"
_PREFIX = struct.Struct(">8sI")
_MAX_IMAGE_BYTES = 6 * 1024 * 1024
_MAX_HEADER_BYTES = 4096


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
    if identity.project_id != project_id:
        raise BackupRestoreError("Backup project ID does not match the verified package.")
    if not isinstance(image, bytes) or not image or len(image) > _MAX_IMAGE_BYTES:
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
    try:
        raw = json.loads(backup[_PREFIX.size:image_start].decode("utf-8"))
        if not isinstance(raw, dict) or set(raw) != {
            "schema", "project_id", "version", "board_variant",
            "image_size_bytes", "sha256", "image_format",
            "minimum_manager_protocol",
        }:
            raise ValueError("unexpected metadata fields")
        if type(raw["schema"]) is not int or raw["schema"] != 1:
            raise ValueError("unsupported schema")
        identity = PackageIdentity(
            raw["project_id"], raw["version"], raw["board_variant"],
            raw["image_size_bytes"], raw["sha256"], raw["image_format"],
            raw["minimum_manager_protocol"],
        )
    except (UnicodeDecodeError, json.JSONDecodeError, KeyError, TypeError, ValueError) as exc:
        raise BackupRestoreError("Backup metadata is malformed or unsupported.") from exc

    image = backup[image_start:]
    if not isinstance(identity.project_id, str) or not identity.project_id:
        raise BackupRestoreError("Backup project ID is invalid.")
    if type(identity.image_size_bytes) is not int or not 0 < identity.image_size_bytes <= _MAX_IMAGE_BYTES:
        raise BackupRestoreError("Backup image size is outside supported bounds.")
    if len(image) != identity.image_size_bytes:
        raise BackupRestoreError("Backup image length does not match metadata.")
    if identity.board_variant not in {"ospi", "qspi"} or identity.image_format != "esp32-app-v1":
        raise BackupRestoreError("Backup board or image format is unsupported.")
    if not isinstance(identity.sha256, str) or len(identity.sha256) != 64:
        raise BackupRestoreError("Backup SHA-256 metadata is invalid.")
    try:
        int(identity.sha256, 16)
    except ValueError as exc:
        raise BackupRestoreError("Backup SHA-256 metadata is invalid.") from exc
    if hashlib.sha256(image).hexdigest() != identity.sha256.lower():
        raise BackupRestoreError("Backup image digest verification failed.")

    descriptor = verifier(identity, image)
    if not isinstance(descriptor, VerifiedPackageDescriptor) or descriptor.identity != identity:
        raise BackupRestoreError("Trusted verifier did not authenticate this exact backup.")
    return repository.install(descriptor, image)
