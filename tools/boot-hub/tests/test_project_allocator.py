import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from project_allocator import (
    AppSlot,
    InstallPlanningError,
    ProjectPackage,
    plan_install,
)


HASH = "a" * 64


def package(variant="ospi", size=900_000, signature=True, protocol=1):
    return ProjectPackage(
        project_id="sample-radio",
        version="1.2.3",
        board_variant=variant,
        image_size_bytes=size,
        sha256=HASH,
        signature_verified=signature,
        image_format="esp32-app-v1",
        minimum_manager_protocol=protocol,
    )


class ProjectAllocatorTests(unittest.TestCase):
    def setUp(self):
        self.slots = [
            AppSlot("small", "app_small", 0x10000, 1_000_000, "ospi", "empty"),
            AppSlot("large", "app_large", 0x110000, 3_000_000, "ospi", "empty"),
            AppSlot("qspi", "app_qspi", 0x410000, 3_000_000, "qspi", "empty"),
        ]

    def test_best_fit_selects_smallest_compatible_slot(self):
        plan = plan_install(self.slots, package(), board_variant="ospi", manager_protocol=1)
        self.assertEqual(plan.target_slot_id, "small")
        self.assertEqual(plan.operation, "install")

    def test_board_mismatch_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "Board mismatch"):
            plan_install(self.slots, package("qspi"), board_variant="ospi", manager_protocol=1)

    def test_unverified_signature_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "signature"):
            plan_install(self.slots, package(signature=False), board_variant="ospi", manager_protocol=1)

    def test_newer_installer_protocol_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "newer"):
            plan_install(self.slots, package(protocol=2), board_variant="ospi", manager_protocol=1)

    def test_update_preserves_existing_installation(self):
        slots = [
            AppSlot("current", "app0", 0x10000, 3_000_000, "ospi", "installed", "install-1", "sample-radio"),
            AppSlot("spare", "app1", 0x310000, 3_000_000, "ospi", "empty"),
        ]
        plan = plan_install(
            slots, package(size=2_000_000), board_variant="ospi",
            manager_protocol=1, current_install_id="install-1"
        )
        self.assertEqual(plan.operation, "update")
        self.assertEqual(plan.target_slot_id, "spare")
        self.assertEqual(plan.preserve_install_id, "install-1")
        self.assertFalse(plan.requires_verified_backup)

    def test_update_cannot_target_a_different_project_identity(self):
        slots = [
            AppSlot("current", "app0", 0x10000, 3_000_000, "ospi", "installed", "install-1", "other-project"),
            AppSlot("spare", "app1", 0x310000, 3_000_000, "ospi", "empty"),
        ]
        with self.assertRaisesRegex(InstallPlanningError, "different project"):
            plan_install(
                slots, package(size=2_000_000), board_variant="ospi",
                manager_protocol=1, current_install_id="install-1"
            )

    def test_in_place_update_permission_must_be_explicit_boolean(self):
        with self.assertRaisesRegex(InstallPlanningError, "explicit boolean"):
            plan_install(
                self.slots, package(), board_variant="ospi",
                manager_protocol=1, allow_in_place_update="yes"
            )

    def test_in_place_update_requires_backup_and_confirmation(self):
        slots = [
            AppSlot("current", "app0", 0x10000, 3_000_000, "ospi", "installed", "install-1", "sample-radio")
        ]
        with self.assertRaisesRegex(InstallPlanningError, "No spare"):
            plan_install(
                slots, package(size=2_000_000), board_variant="ospi",
                manager_protocol=1, current_install_id="install-1"
            )
        plan = plan_install(
            slots, package(size=2_000_000), board_variant="ospi",
            manager_protocol=1, current_install_id="install-1",
            allow_in_place_update=True
        )
        self.assertEqual(plan.operation, "in-place-update")
        self.assertTrue(plan.requires_verified_backup)
        self.assertTrue(plan.requires_explicit_confirmation)

    def test_too_large_package_is_rejected(self):
        with self.assertRaisesRegex(InstallPlanningError, "No compatible empty"):
            plan_install(self.slots, package(size=4_000_000), board_variant="ospi", manager_protocol=1)


    def test_duplicate_slot_ids_are_rejected(self):
        slots = self.slots + [
            AppSlot("small", "app_extra", 0x510000, 1_000_000, "ospi", "empty")
        ]
        with self.assertRaisesRegex(InstallPlanningError, "Duplicate app slot ID"):
            plan_install(slots, package(), board_variant="ospi", manager_protocol=1)

    def test_overlapping_slots_in_same_board_layout_are_rejected(self):
        slots = [
            AppSlot("one", "app_one", 0x10000, 0x200000, "ospi", "empty"),
            AppSlot("two", "app_two", 0x200000, 0x100000, "ospi", "empty"),
        ]
        with self.assertRaisesRegex(InstallPlanningError, "overlap"):
            plan_install(slots, package(), board_variant="ospi", manager_protocol=1)

    def test_same_offsets_in_different_board_profiles_are_allowed(self):
        slots = [
            AppSlot("ospi", "app_ospi", 0x10000, 0x200000, "ospi", "empty"),
            AppSlot("qspi", "app_qspi", 0x10000, 0x200000, "qspi", "empty"),
        ]
        plan = plan_install(slots, package(), board_variant="ospi", manager_protocol=1)
        self.assertEqual(plan.target_slot_id, "ospi")

    def test_slot_ids_and_labels_may_repeat_across_board_profiles(self):
        slots = [
            AppSlot("app0", "app0", 0x10000, 0x200000, "ospi", "empty"),
            AppSlot("app0", "app0", 0x10000, 0x200000, "qspi", "empty"),
        ]
        plan = plan_install(slots, package(), board_variant="ospi", manager_protocol=1)
        self.assertEqual(plan.target_slot_id, "app0")

    def test_non_boolean_signature_status_is_rejected(self):
        bad = ProjectPackage("sample-radio", "1.2.3", "ospi", 500_000, HASH, "true", "esp32-app-v1", 1)
        with self.assertRaisesRegex(InstallPlanningError, "explicit boolean"):
            plan_install(self.slots, bad, board_variant="ospi", manager_protocol=1)

    def test_invalid_slot_capacity_is_rejected(self):
        slots = [
            AppSlot("bad", "app_bad", 0x10000, True, "ospi", "empty")
        ]
        with self.assertRaisesRegex(InstallPlanningError, "capacity"):
            plan_install(slots, package(), board_variant="ospi", manager_protocol=1)

    def test_invalid_hash_is_rejected(self):
        bad = ProjectPackage("sample-radio", "1.2.3", "ospi", 500_000, "not-a-hash", True, "esp32-app-v1", 1)
        with self.assertRaisesRegex(InstallPlanningError, "SHA-256"):
            plan_install(self.slots, bad, board_variant="ospi", manager_protocol=1)


if __name__ == "__main__":
    unittest.main()
