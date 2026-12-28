import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from verified_package import (
    PackageIdentity,
    VerifiedPackageDescriptor,
    _issue_verification_receipt,
)

from project_allocator import (
    AppSlot,
    InstallPlanningError,
    ProjectPackage,
    plan_install,
)


HASH = "a" * 64


def package(variant="ospi", size=900_000, signature=True, protocol=1):
    identity = PackageIdentity(
        project_id="sample-radio",
        version="1.2.3",
        board_variant=variant,
        image_size_bytes=size,
        sha256=HASH,
        image_format="esp32-app-v1",
        minimum_manager_protocol=protocol,
    )
    if not signature:
        return object()
    receipt = _issue_verification_receipt(
        identity,
        verifier_id="test-verifier",
        key_id="test-key",
        signature_algorithm="test-only",
    )
    return VerifiedPackageDescriptor(identity=identity, receipt=receipt)
