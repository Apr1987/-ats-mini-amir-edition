import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from verified_package import (
    PackageIdentity,
    VerifiedPackageDescriptor,
    VerificationReceipt,
    _issue_verification_receipt,
)
from project_allocator import AppSlot, InstallPlanningError, plan_install


HASH = "a" * 64


def package(variant="ospi", size=900_000, protocol=1, digest=HASH):
    identity = PackageIdentity(
        project_id="sample-radio",
        version="1.2.3",
        board_variant=variant,
        image_size_bytes=size,
        sha256=digest,
        image_format="esp32-app-v1",
        minimum_manager_protocol=protocol,
    )
    receipt = _issue_verification_receipt(
        identity,
        verifier_id="test-verifier",
        key_id="test-key",
        signature_algorithm="test-only",
    )
    return VerifiedPackageDescriptor(identity=identity, receipt=receipt)


class ProjectAllocatorTests(unittest.TestCase):
    def setUp(self):
        self.slots = [
            AppSlot("small", "app_small", 0x10000, 0x100000, "ospi", "empty"),
            AppSlot("large", "app_large", 0x110000, 0x300000, "ospi", "empty"),
            AppSlot("qspi", "app_qspi", 0x410000, 0x300000, "qspi", "empty"),
        ]

    def test_best_fit_selects_smallest_compatible_slot(self):
        plan = plan_install(
            self.slots, package(), board_variant="ospi", manager_protocol=1
        )
        self.assertEqual(plan.target_slot_id, "small")
        self.assertEqual(plan.operation, "install")

    def test_boolean_signature_claim_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "verifier-bound"):
            plan_install(
                self.slots, True, board_variant="ospi", manager_protocol=1
            )

    def test_board_mismatch_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "Board mismatch"):
            plan_install(
                self.slots, package("qspi"), board_variant="ospi", manager_protocol=1
            )

    def test_newer_installer_protocol_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "newer"):
            plan_install(
                self.slots, package(protocol=2),
                board_variant="ospi", manager_protocol=1,
            )

    def test_update_preserves_existing_installation(self):
        slots = [
            AppSlot(
                "current", "app0", 0x10000, 0x300000, "ospi",
                "installed", "install-1", "sample-radio",
            ),
            AppSlot("spare", "app1", 0x310000, 0x300000, "ospi", "empty"),
        ]
        plan = plan_install(
            slots, package(size=2_000_000), board_variant="ospi",
            manager_protocol=1, current_install_id="install-1",
        )
        self.assertEqual(plan.operation, "update")
        self.assertEqual(plan.target_slot_id, "spare")
        self.assertEqual(plan.preserve_install_id, "install-1")
        self.assertFalse(plan.requires_verified_backup)

    def test_update_cannot_target_a_different_project_identity(self):
        slots = [
            AppSlot(
                "current", "app0", 0x10000, 0x300000, "ospi",
                "installed", "install-1", "other-project",
            ),
            AppSlot("spare", "app1", 0x310000, 0x300000, "ospi", "empty"),
        ]
        with self.assertRaisesRegex(InstallPlanningError, "different project"):
            plan_install(
                slots, package(size=2_000_000), board_variant="ospi",
                manager_protocol=1, current_install_id="install-1",
            )

    def test_in_place_update_permission_must_be_explicit_boolean(self):
        with self.assertRaisesRegex(InstallPlanningError, "explicit boolean"):
            plan_install(
                self.slots, package(), board_variant="ospi",
                manager_protocol=1, allow_in_place_update="yes",
            )

    def test_in_place_update_requires_backup_and_confirmation(self):
        slots = [
            AppSlot(
                "current", "app0", 0x10000, 0x300000, "ospi",
                "installed", "install-1", "sample-radio",
            )
        ]
        with self.assertRaisesRegex(InstallPlanningError, "No spare"):
            plan_install(
                slots, package(size=2_000_000), board_variant="ospi",
                manager_protocol=1, current_install_id="install-1",
            )
        plan = plan_install(
            slots, package(size=2_000_000), board_variant="ospi",
            manager_protocol=1, current_install_id="install-1",
            allow_in_place_update=True,
        )
        self.assertEqual(plan.operation, "in-place-update")
        self.assertTrue(plan.requires_verified_backup)
        self.assertTrue(plan.requires_explicit_confirmation)

    def test_too_large_package_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "No compatible empty"):
            plan_install(
                self.slots, package(size=4_000_000),
                board_variant="ospi", manager_protocol=1,
            )

    def test_duplicate_slot_ids_are_rejected(self):
        slots = self.slots + [
            AppSlot("small", "app_extra", 0x510000, 0x100000, "ospi", "empty")
        ]
        with self.assertRaisesRegex(InstallPlanningError, "Duplicate app slot ID"):
            plan_install(
                slots, package(), board_variant="ospi", manager_protocol=1
            )

    def test_overlapping_slots_in_same_board_layout_are_rejected(self):
        slots = [
            AppSlot("one", "app_one", 0x10000, 0x200000, "ospi", "empty"),
            AppSlot("two", "app_two", 0x200000, 0x100000, "ospi", "empty"),
        ]
        with self.assertRaisesRegex(InstallPlanningError, "overlap"):
            plan_install(
                slots, package(), board_variant="ospi", manager_protocol=1
            )

    def test_same_offsets_in_different_board_profiles_are_allowed(self):
        slots = [
            AppSlot("ospi", "app_ospi", 0x10000, 0x200000, "ospi", "empty"),
            AppSlot("qspi", "app_qspi", 0x10000, 0x200000, "qspi", "empty"),
        ]
        plan = plan_install(
            slots, package(), board_variant="ospi", manager_protocol=1
        )
        self.assertEqual(plan.target_slot_id, "ospi")

    def test_slot_ids_and_labels_may_repeat_across_board_profiles(self):
        slots = [
            AppSlot("app0", "app0", 0x10000, 0x200000, "ospi", "empty"),
            AppSlot("app0", "app0", 0x10000, 0x200000, "qspi", "empty"),
        ]
        plan = plan_install(
            slots, package(), board_variant="ospi", manager_protocol=1
        )
        self.assertEqual(plan.target_slot_id, "app0")

    def test_verification_receipt_must_match_exact_package_identity(self):
        verified = package()
        altered_identity = PackageIdentity(
            project_id="different-project",
            version=verified.identity.version,
            board_variant=verified.identity.board_variant,
            image_size_bytes=verified.identity.image_size_bytes,
            sha256=verified.identity.sha256,
            image_format=verified.identity.image_format,
            minimum_manager_protocol=verified.identity.minimum_manager_protocol,
        )
        with self.assertRaisesRegex(ValueError, "does not match"):
            VerifiedPackageDescriptor(
                identity=altered_identity, receipt=verified.receipt
            )

    def test_verification_receipt_cannot_be_forged_by_direct_construction(self):
        identity = package().identity
        with self.assertRaisesRegex(TypeError, "only be issued"):
            VerificationReceipt(
                identity, "fake", "fake", "fake", "package-bytes", _issuer_token=object()
            )

    def test_partition_range_must_fit_32_bit_esp_address_space(self):
        slots = [
            AppSlot(
                "overflow", "app_overflow", 0xFFFF0000, 0x20000,
                "ospi", "empty",
            )
        ]
        with self.assertRaisesRegex(InstallPlanningError, "32-bit address space"):
            plan_install(
                slots, package(), board_variant="ospi", manager_protocol=1
            )

    def test_unaligned_app_partition_geometry_is_rejected(self):
        slots = [AppSlot("bad", "app_bad", 0x10001, 0x200000, "ospi", "empty")]
        with self.assertRaisesRegex(InstallPlanningError, "unaligned app partition offset"):
            plan_install(slots, package(), board_variant="ospi", manager_protocol=1)
        slots = [AppSlot("bad", "app_bad", 0x10000, 0x200001, "ospi", "empty")]
        with self.assertRaisesRegex(InstallPlanningError, "unaligned app partition capacity"):
            plan_install(slots, package(), board_variant="ospi", manager_protocol=1)

    def test_slot_state_must_match_installation_identity(self):
        slots = [AppSlot("bad", "app_bad", 0x10000, 0x200000, "ospi",
                         "empty", "stale-install", "sample-radio")]
        with self.assertRaisesRegex(InstallPlanningError, "cannot retain"):
            plan_install(slots, package(), board_variant="ospi", manager_protocol=1)

    def test_manager_protocol_must_fit_device_wire_field(self):
        with self.assertRaisesRegex(InstallPlanningError, "non-negative integer"):
            plan_install(self.slots, package(), board_variant="ospi", manager_protocol=65536)

    def test_invalid_slot_capacity_is_rejected(self):
        slots = [
            AppSlot("bad", "app_bad", 0x10000, True, "ospi", "empty")
        ]
        with self.assertRaisesRegex(InstallPlanningError, "capacity"):
            plan_install(
                slots, package(), board_variant="ospi", manager_protocol=1
            )

    def test_invalid_hash_is_rejected_before_planning(self):
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            package(digest="not-a-hash")


if __name__ == "__main__":
    unittest.main()
