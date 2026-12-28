from __future__ import annotations

from dataclasses import dataclass, field
import re


_ISSUER_TOKEN = object()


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
    _issuer_token: object = field(repr=False, compare=False)

    def __init__(
        self,
        identity: PackageIdentity,
        verifier_id: str,
        key_id: str,
        signature_algorithm: str,
        *,
        _issuer_token: object,
    ) -> None:
        if _issuer_token is not _ISSUER_TOKEN:
            raise TypeError("VerificationReceipt can only be issued by a verifier adapter.")
        object.__setattr__(self, "identity", identity)
        object.__setattr__(self, "verifier_id", verifier_id)
        object.__setattr__(self, "key_id", key_id)
        object.__setattr__(self, "signature_algorithm", signature_algorithm)
        object.__setattr__(self, "_issuer_token", _issuer_token)


def _issue_verification_receipt(
    identity: PackageIdentity,
    *,
    verifier_id: str,
    key_id: str,
    signature_algorithm: str,
) -> VerificationReceipt:
    """Private adapter seam. Production implementation must verify bytes first."""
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
        _issuer_token=_ISSUER_TOKEN,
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
        if not isinstance(identity.project_id, str) or not identity.project_id.strip():
            raise ValueError("Package project ID must not be empty.")
        if not isinstance(identity.version, str) or not identity.version.strip():
            raise ValueError("Package version must not be empty.")
        if (
            not isinstance(identity.board_variant, str)
            or identity.board_variant not in {"ospi", "qspi"}
        ):
            raise ValueError("Unsupported package board variant.")
        if type(identity.image_size_bytes) is not int or identity.image_size_bytes <= 0:
            raise ValueError("Package image size must be a positive integer.")
        if not isinstance(identity.sha256, str) or not re.fullmatch(
            r"[0-9a-fA-F]{64}", identity.sha256
        ):
            raise ValueError("Package SHA-256 must contain exactly 64 hexadecimal characters.")
        if not isinstance(identity.image_format, str) or identity.image_format != "esp32-app-v1":
            raise ValueError(f"Unsupported image format: {identity.image_format}.")
        if (
            type(identity.minimum_manager_protocol) is not int
            or identity.minimum_manager_protocol < 0
        ):
            raise ValueError("Package minimum manager protocol must be non-negative.")
