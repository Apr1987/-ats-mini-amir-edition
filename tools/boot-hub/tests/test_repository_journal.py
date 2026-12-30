import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from repository_journal import (
    JournalError,
    JournalOperation,
    JournalPhase,
    RecoveryAction,
    RedundantRepositoryJournal,
    decode_journal_record,
    encode_journal_record,
)


class RepositoryJournalTests(unittest.TestCase):
    def setUp(self):
        self.journal = RedundantRepositoryJournal()
        self.journal.initialize()

    def begin_update(self):
        return self.journal.begin(
            "tx-001", JournalOperation.UPDATE, "radio",
            old_allocation_id="radio-v1", new_allocation_id="radio-v2",
        )

    def test_initialize_refuses_nonblank_corrupt_journal_copies(self):
        journal = RedundantRepositoryJournal([{"bad": "copy"}, None])
        with self.assertRaisesRegex(JournalError, "recovery is required"):
            journal.initialize()

    def test_initial_state_has_no_recovery_action(self):
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.NONE)

    def test_prepared_and_staged_recover_by_aborting_new_copy(self):
        self.begin_update()
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.ABORT_NEW_KEEP_OLD)
        self.journal.advance(JournalPhase.IMAGE_STAGED)
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.ABORT_NEW_KEEP_OLD)

    def test_registry_commit_requires_cleanup_recovery(self):
        self.begin_update()
        self.journal.advance(JournalPhase.IMAGE_STAGED)
        self.journal.advance(JournalPhase.REGISTRY_COMMITTED)
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.FINISH_OLD_CLEANUP)

    def test_completed_transaction_has_no_recovery_action(self):
        self.begin_update()
        self.journal.advance(JournalPhase.IMAGE_STAGED)
        self.journal.advance(JournalPhase.REGISTRY_COMMITTED)
        self.journal.advance(JournalPhase.CLEANUP_COMPLETE)
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.NONE)

    def test_skipping_phase_is_rejected(self):
        self.begin_update()
        with self.assertRaisesRegex(JournalError, "transition"):
            self.journal.advance(JournalPhase.REGISTRY_COMMITTED)

    def test_active_transaction_identity_is_immutable(self):
        self.begin_update()
        with self.assertRaisesRegex(JournalError, "identity"):
            self.journal.begin(
                "tx-002", JournalOperation.UPDATE, "radio",
                old_allocation_id="radio-v1", new_allocation_id="radio-v3",
            )

    def test_torn_write_preserves_previous_valid_phase(self):
        self.begin_update()
        with self.assertRaisesRegex(JournalError, "interrupted"):
            self.journal.advance(JournalPhase.IMAGE_STAGED, simulate_torn_write=True)
        self.assertEqual(self.journal.load()[0].phase, JournalPhase.PREPARED)
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.ABORT_NEW_KEEP_OLD)

    def test_crc_corruption_is_rejected(self):
        envelope = encode_journal_record(self.journal.load()[0])
        envelope["crc32"] ^= 1
        self.assertIsNone(decode_journal_record(envelope))

    def test_install_and_uninstall_require_correct_allocation_shape(self):
        with self.assertRaisesRegex(JournalError, "old allocation"):
            self.journal.begin(
                "tx-install", JournalOperation.INSTALL, "radio",
                old_allocation_id="unexpected", new_allocation_id="radio-v1",
            )
        with self.assertRaisesRegex(JournalError, "new allocation"):
            self.journal.begin(
                "tx-uninstall", JournalOperation.UNINSTALL, "radio",
                old_allocation_id="radio-v1", new_allocation_id="unexpected",
            )


    def test_new_transaction_must_use_begin_after_cleanup(self):
        self.begin_update()
        self.journal.advance(JournalPhase.IMAGE_STAGED)
        self.journal.advance(JournalPhase.REGISTRY_COMMITTED)
        self.journal.advance(JournalPhase.CLEANUP_COMPLETE)
        with self.assertRaisesRegex(JournalError, "begin"):
            self.journal.advance(JournalPhase.PREPARED)
        record = self.journal.begin(
            "tx-002", JournalOperation.INSTALL, "scanner",
            new_allocation_id="scanner-v1",
        )
        self.assertEqual(record.transaction_id, "tx-002")

    def test_uninstall_can_commit_without_image_staging(self):
        self.journal.begin(
            "tx-remove", JournalOperation.UNINSTALL, "radio",
            old_allocation_id="radio-v1",
        )
        self.journal.advance(JournalPhase.REGISTRY_COMMITTED)
        self.assertEqual(self.journal.recovery_action(), RecoveryAction.FINISH_OLD_CLEANUP)

    def test_uninstall_cannot_claim_image_staged(self):
        self.journal.begin(
            "tx-remove", JournalOperation.UNINSTALL, "radio",
            old_allocation_id="radio-v1",
        )
        with self.assertRaisesRegex(JournalError, "no image staging"):
            self.journal.advance(JournalPhase.IMAGE_STAGED)

    def test_new_transaction_can_start_after_cleanup(self):
        self.begin_update()
        self.journal.advance(JournalPhase.IMAGE_STAGED)
        self.journal.advance(JournalPhase.REGISTRY_COMMITTED)
        self.journal.advance(JournalPhase.CLEANUP_COMPLETE)
        record = self.journal.begin(
            "tx-002", JournalOperation.INSTALL, "scanner",
            new_allocation_id="scanner-v1",
        )
        self.assertEqual(record.sequence, 5)
        self.assertEqual(record.transaction_id, "tx-002")

    def test_unicode_identifiers_round_trip(self):
        record = self.journal.begin(
            "تراکنش-۱", JournalOperation.INSTALL, "رادیو",
            new_allocation_id="تصویر-نسخه-۱",
        )
        loaded = self.journal.load()[0]
        self.assertEqual(loaded, record)
        self.assertEqual(loaded.project_id, "رادیو")


if __name__ == "__main__":
    unittest.main()
