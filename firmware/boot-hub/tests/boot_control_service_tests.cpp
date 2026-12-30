#include "boot_control_service.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

using namespace amir::boot_hub;

namespace {

constexpr std::size_t kSectorSize = 4096;

class MemoryStorage final : public IBootRecordStorage {
 public:
  MemoryStorage() {
    for (auto& slot : slots_) slot.fill(0xFF);
  }

  StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    if (fail_next_read_) {
      fail_next_read_ = false;
      return StoreIoStatus::Error;
    }
    std::copy_n(slots_[slot].begin(), kBootRecordSize, out.begin());
    if (corrupt_readback_pending_) {
      slots_[slot][0] ^= 0x01U;
      out[0] = slots_[slot][0];
      corrupt_readback_pending_ = false;
    }
    return StoreIoStatus::Ok;
  }

  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    if (fail_next_erase_) {
      fail_next_erase_ = false;
      return StoreIoStatus::Error;
    }
    slots_[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }

  StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    out = std::all_of(slots_[slot].begin(), slots_[slot].end(),
                      [](std::uint8_t byte) { return byte == 0xFF; });
    return StoreIoStatus::Ok;
  }

  StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    if (fail_next_write_) {
      fail_next_write_ = false;
      return StoreIoStatus::Error;
    }
    const std::size_t limit = fail_after_bytes_ < data.size()
        ? fail_after_bytes_ : data.size();
    for (std::size_t i = 0; i < limit; ++i) {
      if ((slots_[slot][i] & data[i]) != data[i])
        return StoreIoStatus::Error;
      slots_[slot][i] &= data[i];
    }
    if (fail_after_bytes_ < data.size()) {
      fail_after_bytes_ = data.size();
      return StoreIoStatus::Error;
    }
    if (corrupt_next_readback_) {
      corrupt_readback_pending_ = true;
      corrupt_next_readback_ = false;
    }
    return StoreIoStatus::Ok;
  }

  void failNextRead() noexcept { fail_next_read_ = true; }
  void failNextErase() noexcept { fail_next_erase_ = true; }
  void failNextWrite() noexcept { fail_next_write_ = true; }
  void failNextWriteAfter(std::size_t bytes) noexcept {
    fail_after_bytes_ = bytes;
  }
  void corruptNextReadback() noexcept { corrupt_next_readback_ = true; }

  void seedRecord(const BootRecord& record) {
    std::array<std::uint8_t, kBootRecordSize> bytes{};
    assert(encodeBootRecord(record, bytes));
    std::copy(bytes.begin(), bytes.end(), slots_[0].begin());
  }

 private:
  bool fail_next_read_ = false;
  bool fail_next_erase_ = false;
  bool fail_next_write_ = false;
  bool corrupt_next_readback_ = false;
  bool corrupt_readback_pending_ = false;
  std::size_t fail_after_bytes_ = kBootRecordSize;
  std::array<std::array<std::uint8_t, kSectorSize>, 2> slots_{};
};

class Projects final : public IProjectAvailability {
 public:
  bool isLaunchable(std::string_view id) const override {
    return id == "radio-a" || id == "radio-b";
  }
};

void setRunning(BootRecord& record, const char* id) {
  record.phase = BootPhase::Running;
  record.launch_slot = kBootLaunchSlotPrimary;
  record.launch_request_project_id.clear();
  record.running_project_id = id;
  ++record.sequence;
}

}  // namespace

int main() {
  MemoryStorage storage;
  BootControlStore store(storage);
  BootControlService service(store);
  Projects projects;

  BootRecord initial{};
  assert(service.initialize(initial) == StoreStatus::Ok);

  assert(service.requestLaunch("radio-a", projects) ==
         BootControlServiceStatus::Ok);
  BootRecord current{};
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 1);
  assert(current.phase == BootPhase::Requested);
  assert(current.launch_request_project_id == "radio-a");

  BootDecision decision{};
  assert(service.decide(projects, decision) == BootControlServiceStatus::Ok);
  assert(decision.target == BootTarget::Project);
  assert(decision.reason == BootDecisionReason::LaunchReady);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 1);  // A no-op decision must not wear the journal.

  assert(service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 2);
  assert(current.preferred_project_id == "radio-b");

  // Re-selecting the same preferred project is a no-op and must not
  // increment the durable journal sequence.
  assert(service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 2);

  // Clearing the preferred project is an explicit, durable operation.
  assert(service.setPreferred("", projects) == BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 3);
  assert(current.preferred_project_id.empty());
  assert(service.setPreferred("", projects) == BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 3);

  // A non-empty but unavailable project cannot become the preferred target.
  assert(service.setPreferred("missing", projects) ==
         BootControlServiceStatus::PolicyRejected);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 3);

  assert(service.requestLaunch("missing", projects) ==
         BootControlServiceStatus::PolicyRejected);
  assert(service.requestLaunch("bad/id", projects) ==
         BootControlServiceStatus::PolicyRejected);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 3);  // Rejected requests never write a record.

  // Cooperative health confirmation is explicit and bound to the exact
  // currently running project. A mismatched ID cannot bless another image.
  setRunning(current, "radio-b");
  assert(store.commit(current) == StoreStatus::Ok);
  assert(service.confirmProjectHealthy("radio-a") ==
         BootControlServiceStatus::InvalidTransition);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.phase == BootPhase::Running);
  assert(current.running_project_id == "radio-b");
  assert(service.confirmProjectHealthy("radio-b") ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.phase == BootPhase::ReturnManager);
  assert(current.launch_slot == kBootLaunchSlotEmpty);
  assert(current.running_project_id == "radio-b");
  assert(service.reconcilePreviousRun(BootResetReason::Software, false, 2) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.last_known_good_project_id == "radio-b");
  assert(current.phase == BootPhase::Idle);
  assert(current.running_project_id.empty());

  // A watchdog fault is persisted before the manager can accept another
  // launch request. The threshold is evaluated across separate runs.
  setRunning(current, "radio-a");
  assert(store.commit(current) == StoreStatus::Ok);
  assert(service.reconcilePreviousRun(BootResetReason::Watchdog, false, 2) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.phase == BootPhase::Idle);
  assert(current.consecutive_fault_count == 1);
  assert(current.unhealthy_project_id.empty());

  assert(service.requestLaunch("radio-a", projects) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  setRunning(current, "radio-a");
  assert(store.commit(current) == StoreStatus::Ok);
  assert(service.reconcilePreviousRun(BootResetReason::Panic, false, 2) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.unhealthy_project_id == "radio-a");
  assert(current.consecutive_fault_count == 2);

  assert(service.requestLaunch("radio-a", projects) ==
         BootControlServiceStatus::PolicyRejected);
  assert(service.requestLaunch("radio-a", projects, true) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.unhealthy_project_id.empty());
  assert(current.phase == BootPhase::Requested);

  // If a requested project becomes unavailable, decide() clears the stale
  // request durably and returns the manager target.
  class NoProjects final : public IProjectAvailability {
   public:
    bool isLaunchable(std::string_view) const override { return false; }
  } none;
  assert(service.decide(none, decision) == BootControlServiceStatus::Ok);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::ProjectNotLaunchable);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.phase == BootPhase::Idle);
  assert(current.launch_request_project_id.empty());

  assert(service.reconcilePreviousRun(BootResetReason::Unknown, false, 0) ==
         BootControlServiceStatus::InvalidTransition);

  // A failed inactive-slot write must not damage the last committed record.
  assert(service.load(current) == BootControlServiceStatus::Ok);
  const BootRecord before_failed_commit = current;
  storage.failNextWrite();
  assert(service.setPreferred("radio-a", projects) ==
         BootControlServiceStatus::StoreError);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_failed_commit.sequence);
  assert(current.preferred_project_id ==
         before_failed_commit.preferred_project_id);

  // Simulate power loss after only a prefix of the inactive journal record
  // has been programmed. The prior committed copy must remain authoritative.
  const BootRecord before_torn_write = current;
  storage.failNextWriteAfter(37U);
  assert(service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::StoreError);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_torn_write.sequence);
  assert(current.preferred_project_id ==
         before_torn_write.preferred_project_id);

  // A later transaction must be able to overwrite/recover the torn inactive
  // slot without losing the last known-good record.
  assert(service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_torn_write.sequence + 1U);
  assert(current.preferred_project_id == "radio-b");

  // A successful flash program followed by a corrupted read-back must be
  // rejected, while the other journal copy remains readable and authoritative.
  const BootRecord before_bad_readback = current;
  storage.corruptNextReadback();
  assert(service.setPreferred("radio-a", projects) ==
         BootControlServiceStatus::StoreError);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_bad_readback.sequence);
  assert(current.preferred_project_id ==
         before_bad_readback.preferred_project_id);

  // The next transaction erases and replaces the bad inactive copy.
  assert(service.setPreferred("radio-a", projects) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_bad_readback.sequence + 1U);
  assert(current.preferred_project_id == "radio-a");

  // Read errors must fail closed instead of treating an unreadable journal as
  // blank or initializing over potentially valid boot state.
  storage.failNextRead();
  assert(service.load(current) == BootControlServiceStatus::StoreError);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.preferred_project_id == "radio-a");

  // Failure to erase the inactive sector must preserve the active record.
  const BootRecord before_erase_failure = current;
  storage.failNextErase();
  assert(service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::StoreError);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_erase_failure.sequence);
  assert(current.preferred_project_id ==
         before_erase_failure.preferred_project_id);

  // The next commit should recover normally after the transient erase fault.
  assert(service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == before_erase_failure.sequence + 1U);
  assert(current.preferred_project_id == "radio-b");

  // Bootstrap is strictly one-shot and must never reformat an initialized
  // journal, even when the caller supplies a different initial record.
  assert(service.initialize(BootRecord{}) == StoreStatus::AlreadyInitialized);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.preferred_project_id == "radio-b");

  // A normal external reset of radio-b is not evidence that radio-a failed
  // again. Preserve radio-a's project-scoped history until it runs cleanly.
  setRunning(current, "radio-b");
  assert(store.commit(current) == StoreStatus::Ok);
  assert(service.reconcilePreviousRun(BootResetReason::External, false, 2) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.consecutive_fault_count == 2);
  assert(current.fault_project_id == "radio-a");
  assert(current.unhealthy_project_id.empty());
  setRunning(current, "radio-b");
  assert(store.commit(current) == StoreStatus::Ok);
  assert(service.reconcilePreviousRun(BootResetReason::Software, true, 2) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.last_known_good_project_id == "radio-b");
  assert(current.running_project_id.empty());
  assert(current.phase == BootPhase::Idle);
  // A clean boot of radio-b must not erase radio-a's fault streak.
  assert(current.consecutive_fault_count == 2);
  assert(current.fault_project_id == "radio-a");

  // Only a clean run of the project that faulted clears its own streak.
  setRunning(current, "radio-a");
  assert(store.commit(current) == StoreStatus::Ok);
  assert(service.reconcilePreviousRun(BootResetReason::Software, true, 2) ==
         BootControlServiceStatus::Ok);
  assert(service.load(current) == BootControlServiceStatus::Ok);
  assert(current.last_known_good_project_id == "radio-a");
  assert(current.consecutive_fault_count == 0);
  assert(current.fault_project_id.empty());

  // Sequence rollover is a normal journal transition, not an ordering error.
  MemoryStorage wrap_storage;
  BootControlStore wrap_store(wrap_storage);
  BootControlService wrap_service(wrap_store);
  BootRecord wrap_initial{};
  wrap_initial.sequence = UINT64_MAX;
  wrap_storage.seedRecord(wrap_initial);
  assert(wrap_service.setPreferred("radio-b", projects) ==
         BootControlServiceStatus::Ok);
  assert(wrap_service.load(current) == BootControlServiceStatus::Ok);
  assert(current.sequence == 0);
  assert(current.preferred_project_id == "radio-b");

  std::cout << "BOOT HUB boot control service tests passed\n";
}
