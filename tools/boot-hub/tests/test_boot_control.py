import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from boot_control import (
    BootControlError,
    BootRecord,
    RedundantBootStore,
    decode_record,
    encode_record,
)


class BootControlTests(unittest.TestCase):
    def make_store(self):
        store = RedundantBootStore()
        store.initialize()
        return store

    def test_commit_refuses_to_initialize_or_overwrite_invalid_store(self):
        empty = RedundantBootStore()
        with self.assertRaisesRegex(BootControlError, "initialize or recover"):
            empty.commit(BootRecord())
        corrupt = RedundantBootStore([{"bad": "record"}, None])
        with self.assertRaisesRegex(BootControlError, "not blank"):
            corrupt.initialize()

    def test_decode_rejects_boolean_crc_and_missing_wire_fields(self):
        envelope = encode_record(BootRecord())
        bad_crc = {"payload": envelope["payload"], "crc32": True}
        self.assertIsNone(decode_record(bad_crc))
        missing = {"payload": dict(envelope["payload"]), "crc32": envelope["crc32"]}
        missing["payload"].pop("running_project_id")
        self.assertIsNone(decode_record(missing))

    def test_boot_record_project_ids_match_device_registry_format(self):
        store = self.make_store()
        with self.assertRaisesRegex(BootControlError, "Project ID is invalid"):
            store.request_launch("bad project")
        with self.assertRaisesRegex(BootControlError, "Preferred project ID is invalid"):
            store.set_preferred("a" + "b" * 31)

    def test_initial_record_is_valid(self):
        store = self.make_store()
        loaded = store.load()
        self.assertIsNotNone(loaded)
        self.assertEqual(loaded[0], BootRecord())

    def test_crc_detects_corruption(self):
        envelope = encode_record(BootRecord(preferred_project_id="radio-a"))
        envelope["payload"]["preferred_project_id"] = "tampered"
        self.assertIsNone(decode_record(envelope))

    def test_torn_write_preserves_previous_valid_copy(self):
        store = self.make_store()
        store.set_preferred("radio-a")
        before = store.load()[0]
        with self.assertRaisesRegex(BootControlError, "interrupted"):
            store.commit(
                BootRecord(preferred_project_id="radio-b"),
                simulate_torn_write=True,
            )
        self.assertEqual(store.load()[0], before)

    def test_newest_valid_copy_wins(self):
        store = self.make_store()
        store.set_preferred("radio-a")
        store.set_preferred("radio-b")
        self.assertEqual(store.load()[0].preferred_project_id, "radio-b")

    def test_sequence_rollover_matches_shared_uint64_wire_codec(self):
        newest_before_wrap = encode_record(
            BootRecord(sequence=(1 << 64) - 1, preferred_project_id="radio-a")
        )
        store = RedundantBootStore([newest_before_wrap, None])
        record = store.set_preferred("radio-b")
        self.assertEqual(record.sequence, 0)
        self.assertEqual(store.load()[0].preferred_project_id, "radio-b")

    def test_equal_sequence_conflict_requests_recovery(self):
        first = encode_record(BootRecord(sequence=7, preferred_project_id="radio-a"))
        second = encode_record(BootRecord(sequence=7, preferred_project_id="radio-b"))
        store = RedundantBootStore([first, second])
        self.assertIsNone(store.load())
        decision = store.decide_boot({"radio-a", "radio-b"})
        self.assertEqual(decision.reason, "no-valid-boot-record")

    def test_half_range_sequence_ambiguity_requests_recovery(self):
        first = encode_record(BootRecord(sequence=0, preferred_project_id="radio-a"))
        second = encode_record(BootRecord(sequence=1 << 63, preferred_project_id="radio-b"))
        store = RedundantBootStore([first, second])
        self.assertIsNone(store.load())

    def test_invalid_launch_request_returns_to_manager(self):
        store = self.make_store()
        store.request_launch("missing-project")
        decision = store.decide_boot({"radio-a"})
        self.assertEqual(decision.target, "manager")
        self.assertEqual(decision.reason, "requested-project-not-installed")
        self.assertIsNone(store.load()[0].launch_request_project_id)

    def test_launch_request_is_consumed_before_handoff(self):
        store = self.make_store()
        store.request_launch("radio-a")
        decision = store.decide_boot({"radio-a"})
        self.assertEqual((decision.target, decision.project_id), ("project", "radio-a"))
        record = store.load()[0]
        self.assertIsNone(record.launch_request_project_id)
        self.assertEqual(record.running_project_id, "radio-a")
        # A subsequent reset has no pending one-shot request and returns to manager.
        next_decision = store.decide_boot({"radio-a"})
        self.assertEqual(next_decision.target, "manager")

    def test_cooperative_success_marks_known_good(self):
        store = self.make_store()
        store.request_launch("radio-a")
        store.decide_boot({"radio-a"})
        record = store.reconcile_previous_run(
            reset_reason="software",
            cooperative_boot_ok=True,
        )
        self.assertEqual(record.last_known_good_project_id, "radio-a")
        self.assertEqual(record.consecutive_faults, 0)

    def test_watchdog_fault_marks_unhealthy_at_threshold(self):
        store = self.make_store()
        for _ in range(2):
            store.request_launch("radio-a")
            store.decide_boot({"radio-a"})
            record = store.reconcile_previous_run(reset_reason="watchdog")
        self.assertEqual(record.unhealthy_project_id, "radio-a")
        self.assertEqual(record.consecutive_faults, 2)

    def test_fault_counter_is_scoped_to_project(self):
        store = self.make_store()
        store.request_launch("radio-a")
        store.decide_boot({"radio-a", "radio-b"})
        store.reconcile_previous_run(reset_reason="watchdog")
        store.request_launch("radio-b")
        store.decide_boot({"radio-a", "radio-b"})
        record = store.reconcile_previous_run(reset_reason="watchdog")
        self.assertEqual(record.consecutive_faults, 1)
        self.assertEqual(record.fault_project_id, "radio-b")
        self.assertIsNone(record.unhealthy_project_id)

    def test_malformed_record_field_types_are_rejected(self):
        envelope = encode_record(BootRecord())
        envelope["payload"]["sequence"] = "not-an-integer"
        self.assertIsNone(decode_record(envelope))

    def test_fault_threshold_must_be_positive(self):
        store = self.make_store()
        store.request_launch("radio-a")
        store.decide_boot({"radio-a"})
        with self.assertRaisesRegex(BootControlError, "positive integer"):
            store.reconcile_previous_run(reset_reason="watchdog", fault_threshold=0)

    def test_ambiguous_reset_does_not_mark_project_unhealthy(self):
        store = self.make_store()
        store.request_launch("radio-a")
        store.decide_boot({"radio-a"})
        record = store.reconcile_previous_run(reset_reason="power-on")
        self.assertIsNone(record.unhealthy_project_id)
        self.assertEqual(record.consecutive_faults, 0)

    def test_no_valid_copy_requests_manager_recovery(self):
        store = RedundantBootStore([None, {"payload": {}, "crc32": 1}])
        self.assertIsNone(store.load())
        decision = store.decide_boot({"radio-a"})
        self.assertEqual(decision.target, "manager")
        self.assertEqual(decision.reason, "no-valid-boot-record")


if __name__ == "__main__":
    unittest.main()
