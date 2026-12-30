from __future__ import annotations

from dataclasses import dataclass, field
import re


_ISSUER_TOKEN = object()
_PROJECT_ID = re.compile(r"^[a-z0-9](?:[a-z0-9-]{0,29}[a-z0-9])$")


@dataclass(frozen=True)
class PackageIdentity:
    project_id: str
    version: str
    board_variant: str
    image_size_bytes: int
    sha256: str
    image_format: str
    minimum_manager_protocol: int


@dataclass(frozen=True, init=False)
class VerificationReceipt:
    """Opaque host-side receipt binding verifier output to exact package identity.

    This type prevents accidental Boolean assertions and identity mix-ups. It is
    not a cryptographic boundary in Python: the future device verifier must mint
    receipts only after verifying the exact staged bytes and trusted signature.
    """

    identity: PackageIdentity
    verifier_id: str
    key_id: str
    signature_algorithm: str
    scope: str
    _issuer_token: object = field(repr=False, compare=False)

    def __init__(
        self,
        identity: PackageIdentity,
        verifier_id: str,
        key_id: str,
        signature_algorithm: str,
        scope: str,
        *,
        _issuer_token: object,
    ) -> None:
        if _issuer_token is not _ISSUER_TOKEN:
            raise TypeError("VerificationReceipt can only be issued by a verifier adapter.")
        object.__setattr__(self, "identity", identity)
        object.__setattr__(self, "verifier_id", verifier_id)
        object.__setattr__(self, "key_id", key_id)
        object.__setattr__(self, "signature_algorithm", signature_algorithm)
        object.__setattr__(self, "scope", scope)
        object.__setattr__(self, "_issuer_token", _issuer_token)


def _issue_verification_receipt(
    identity: PackageIdentity,
    *,
    verifier_id: str,
    key_id: str,
    signature_algorithm: str,
    scope: str = "package-bytes",
) -> VerificationReceipt:
    """Private adapter seam. Production implementation must verify its subject first."""
    if scope not in {"signed-manifest", "package-bytes"}:
        raise ValueError("Unsupported verification receipt scope.")
    if (
        not isinstance(verifier_id, str)
        or not verifier_id.strip()
        or not isinstance(key_id, str)
        or not key_id.strip()
        or not isinstance(signature_algorithm, str)
        or not signature_algorithm.strip()
    ):
        raise ValueError("Verifier, key and algorithm identifiers must not be empty.")
    return VerificationReceipt(
        identity,
        verifier_id,
        key_id,
        signature_algorithm,
        scope,
        _issuer_token=_ISSUER_TOKEN,
    )


@dataclass(frozen=True)
class AuthenticatedPackageManifest:
    """Signed-manifest identity accepted before any package download."""

    identity: PackageIdentity
    receipt: VerificationReceipt

    def __post_init__(self) -> None:
        if not isinstance(self.identity, PackageIdentity):
            raise TypeError("Manifest identity must be a PackageIdentity.")
        if not isinstance(self.receipt, VerificationReceipt):
            raise TypeError("A verifier-issued manifest receipt is required.")
        if self.receipt._issuer_token is not _ISSUER_TOKEN:
            raise TypeError("Manifest receipt issuer is invalid.")
        if self.receipt.scope != "signed-manifest":
            raise TypeError("A signed-manifest verification receipt is required.")
        if self.receipt.identity != self.identity:
            raise ValueError("Manifest receipt does not match this package identity.")
        if not isinstance(self.identity.project_id, str) or not _PROJECT_ID.fullmatch(self.identity.project_id):
            raise ValueError("Manifest project ID is invalid or exceeds the boot journal project ID limit.")
        if not isinstance(self.identity.version, str) or not self.identity.version.strip() or len(self.identity.version) > 24:
            raise ValueError("Manifest version must not be empty.")
        if (
            not isinstance(self.identity.board_variant, str)
            or self.identity.board_variant not in {"ospi", "qspi"}
        ):
            raise ValueError("Unsupported manifest board variant.")
        if (
            type(self.identity.image_size_bytes) is not int
            or not 4 <= self.identity.image_size_bytes <= 6 * 1024 * 1024
            or self.identity.image_size_bytes % 4 != 0
        ):
            raise ValueError("Manifest image size must be at least 4 bytes, 4-byte aligned, and within the 6 MiB limit.")
        if not isinstance(self.identity.sha256, str) or not re.fullmatch(
            r"[0-9a-fA-F]{64}", self.identity.sha256
        ):
            raise ValueError("Manifest SHA-256 must contain exactly 64 hexadecimal characters.")
        if self.identity.image_format != "esp32-app-v1":
            raise ValueError("Unsupported manifest image format.")
        if (
            type(self.identity.minimum_manager_protocol) is not int
            or not 0 <= self.identity.minimum_manager_protocol <= 65535
        ):
            raise ValueError("Manifest minimum manager protocol must be non-negative.")


def _issue_manifest_receipt(
    identity: PackageIdentity,
    *,
    verifier_id: str,
    key_id: str,
    signature_algorithm: str,
) -> VerificationReceipt:
    """Private adapter seam. Production code must verify signed manifest bytes first."""
    return _issue_verification_receipt(
        identity,
        verifier_id=verifier_id,
        key_id=key_id,
        signature_algorithm=signature_algorithm,
        scope="signed-manifest",
    )


@dataclass(frozen=True)
class VerifiedPackageDescriptor:
    """Immutable package identity plus a verifier-issued, identity-bound receipt."""

    identity: PackageIdentity
    receipt: VerificationReceipt

    def __post_init__(self) -> None:
        identity = self.identity
        if not isinstance(identity, PackageIdentity):
            raise TypeError("Package identity must be a PackageIdentity.")
        if not isinstance(self.receipt, VerificationReceipt):
            raise TypeError("A verifier-issued VerificationReceipt is required.")
        if self.receipt._issuer_token is not _ISSUER_TOKEN:
            raise TypeError("Verification receipt issuer is invalid.")
        if self.receipt.identity != identity:
            raise ValueError("Verification receipt does not match this package identity.")
        if self.receipt.scope != "package-bytes":
            raise TypeError("A package-bytes verification receipt is required.")
        if not isinstance(identity.project_id, str) or not _PROJECT_ID.fullmatch(identity.project_id):
            raise ValueError("Package project ID is invalid or exceeds the device registry limit.")
        if not isinstance(identity.version, str) or not identity.version.strip() or len(identity.version) > 24:
            raise ValueError("Package version must not be empty.")
        if (
            not isinstance(identity.board_variant, str)
            or identity.board_variant not in {"ospi", "qspi"}
        ):
            raise ValueError("Unsupported package board variant.")
        if (
            type(identity.image_size_bytes) is not int
            or not 4 <= identity.image_size_bytes <= 6 * 1024 * 1024
            or identity.image_size_bytes % 4 != 0
        ):
            raise ValueError("Package image size must be at least 4 bytes, 4-byte aligned, and within the 6 MiB limit.")
        if not isinstance(identity.sha256, str) or not re.fullmatch(
            r"[0-9a-fA-F]{64}", identity.sha256
        ):
            raise ValueError("Package SHA-256 must contain exactly 64 hexadecimal characters.")
        if not isinstance(identity.image_format, str) or identity.image_format != "esp32-app-v1":
            raise ValueError(f"Unsupported image format: {identity.image_format}.")
        if (
            type(identity.minimum_manager_protocol) is not int
            or not 0 <= identity.minimum_manager_protocol <= 65535
        ):
            raise ValueError("Package minimum manager protocol must be non-negative.")
