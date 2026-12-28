#include "boot_policy.hpp"
#include "fixed_boot_control_store.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

using namespace amir::boot_hub;

namespace {

constexpr std::size_t kEraseSectorSize = 4096;
// This reference model intentionally represents exactly one OTA app slot.
constexpr std::uint32_t kOtaAppPartitionCount = 1u;
static_assert(kOtaAppPartitionCount == 1u,
              "transaction reference model currently covers ota_0 only");

class MemoryJournalFlash final : public IBootRecordStorage {
 public:
  MemoryJournalFlash() {
    for (auto& sector : sectors_) sector.fill(0xFF);
  }

  StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot >= sectors_.size()) return StoreIoStatus::Error;
    std::copy_n(sectors_[slot].begin(), kBootRecordSize, out.begin());
    return StoreIoStatus::Ok;
  }

  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot >= sectors_.size()) return StoreIoStatus::Error;
    if (fail_erase_) {
      const auto count = std::min(partial_erase_bytes_, kEraseSectorSize);
      std::fill_n(sectors_[slot].begin(), count, 0xFF);
      fail_erase_ = false;
      return StoreIoStatus::Error;
    }
    sectors_[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }

  StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) override {
    if (slot >= sectors_.size()) return StoreIoStatus::Error;
    out = std::all_of(sectors_[slot].begin(), sectors_[slot].end(),
                      [](std::uint8_t value) { return value == 0xFF; });
    return StoreIoStatus::Ok;
  }

  StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot >= sectors_.size()) return StoreIoStatus::Error;
    const auto count = fail_write_
                           ? std::min(partial_write_bytes_, kBootRecordSize)
                           : kBootRecordSize;
    fail_write_ = false;
    for (std::size_t i = 0; i < count; ++i) {
      if ((sectors_[slot][i] & data[i]) != data[i])
        return StoreIoStatus::Error;
      sectors_[slot][i] &= data[i];
    }
    return count == kBootRecordSize ? StoreIoStatus::Ok
                                    : StoreIoStatus::Error;
  }

  void failNextWriteAfter(std::size_t bytes) {
    partial_write_bytes_ = bytes;
    fail_write_ = true;
  }

  void corruptBothRecords() {
    sectors_[0][0] = 0x00;
    sectors_[1][0] = 0x00;
  }

 private:
  std::array<std::array<std::uint8_t, kEraseSectorSize>, 2> sectors_{};
  std::size_t partial_write_bytes_ = 0;
  bool fail_write_ = false;
  bool fail_erase_ = false;
  std::size_t partial_erase_bytes_ = 0;
};

enum class OtaState : std::uint8_t {
  Erased,
  New,
  PendingVerify,
  Valid,
  Aborted
};

struct OtaEntry {
  std::uint32_t sequence = UINT32_MAX;
  OtaState state = OtaState::Erased;
  bool crc_valid = false;
};

class OtaDataModel {
 public:
  bool clearBoth() {
    for (std::size_t i = 0; i < entries_.size(); ++i) {
      if (fail_erase_index_ == static_cast<int>(i)) {
        fail_erase_index_ = -1;
        return false;
      }
      entries_[i] = OtaEntry{};
    }
    return true;
  }

  bool writeOta0Request() {
    if (tear_next_write_) {
      tear_next_write_ = false;
      entries_[0] = {1u, OtaState::New, false};
      return false;
    }
    entries_[0] = {1u, OtaState::New, true};
    return true;
  }

  void failClearAfterSector(std::size_t erased_sectors) {
    fail_erase_index_ = static_cast<int>(erased_sectors);
  }

  void tearNextWrite() { tear_next_write_ = true; }

  void setStaleSecondEntry() {
    entries_[1] = {2u, OtaState::Valid, true};
  }

  void setPendingVerify() {
    entries_[0] = {1u, OtaState::PendingVerify, true};
  }

  OtaState state(std::size_t index) const {
    assert(index < entries_.size());
    return entries_[index].state;
  }

  bool allErased() const {
    return std::all_of(entries_.begin(), entries_.end(),
                       [](const OtaEntry& entry) {
                         return entry.state == OtaState::Erased;
                       });
  }

  // Narrow model of the pinned ESP-IDF 5.5.6 selector behavior used by this
  // design: two OTA records, highest valid sequence, one ota_0 slot, Factory
  // fallback, and NEW -> PENDING_VERIFY when rollback is enabled.
  enum class Target : std::uint8_t { Factory, Ota0 };

  // The default mirrors the final CI sdkconfig for both board profiles:
  // CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE is not set.
  Target stockSelect(bool rollback_enabled = false,
                     bool ota0_image_valid = true) {
    if (rollback_enabled) {
      for (auto& entry : entries_) {
        if (entry.state == OtaState::PendingVerify)
          entry.state = OtaState::Aborted;
      }
    }

    int active = -1;
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
      const auto& entry = entries_[static_cast<std::size_t>(i)];
      const bool valid = entry.crc_valid &&
                         entry.sequence != UINT32_MAX &&
                         entry.state != OtaState::Erased &&
                         entry.state != OtaState::Aborted;
      if (valid && (active < 0 ||
                    entry.sequence > entries_[static_cast<std::size_t>(active)].sequence))
        active = i;
    }
    if (active < 0) return Target::Factory;

    auto& selected = entries_[static_cast<std::size_t>(active)];
    const std::uint32_t raw_sequence = selected.sequence - 1u;
    const std::uint32_t ota_slot = raw_sequence % kOtaAppPartitionCount;
    assert(ota_slot == 0u);
    if (rollback_enabled && selected.state == OtaState::New)
      selected.state = OtaState::PendingVerify;

    // With exactly one OTA app partition, stock fallback from OTA0 reaches
    // Factory and cannot select another installed project.
    return ota0_image_valid ? Target::Ota0 : Target::Factory;
  }

 private:
  std::array<OtaEntry, 2> entries_{};
  int fail_erase_index_ = -1;
  bool tear_next_write_ = false;
};

class Projects final : public IProjectAvailability {
 public:
  bool isLaunchable(std::string_view id) const override {
    return id == "radio-a" || id == "radio-b";
  }
};

enum class HookResult : std::uint8_t { ContinueToStockSelector, Reset };

bool markRunning(FixedBootRecord& record) {
  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(record, bytes)) return false;
  amir_boot_record_wire_t wire{};
  if (amir_boot_record_wire_decode(bytes.data(), bytes.size(), &wire) !=
      AMIR_BOOT_WIRE_OK)
    return false;
  if (amir_boot_record_mark_running(&wire) != AMIR_BOOT_WIRE_OK) return false;
  if (amir_boot_record_wire_encode(&wire, bytes.data()) != AMIR_BOOT_WIRE_OK)
    return false;
  const auto decoded = decodeFixedBootRecord(bytes.data(), bytes.size());
  if (decoded.status != FixedRecordStatus::Valid) return false;
  record = decoded.record;
  return true;
}

bool markReturnManager(FixedBootRecord& record) {
  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(record, bytes)) return false;
  amir_boot_record_wire_t wire{};
  if (amir_boot_record_wire_decode(bytes.data(), bytes.size(), &wire) !=
      AMIR_BOOT_WIRE_OK)
    return false;
  if (amir_boot_record_mark_return_manager(&wire) != AMIR_BOOT_WIRE_OK)
    return false;
  if (amir_boot_record_wire_encode(&wire, bytes.data()) != AMIR_BOOT_WIRE_OK)
    return false;
  const auto decoded = decodeFixedBootRecord(bytes.data(), bytes.size());
  if (decoded.status != FixedRecordStatus::Valid) return false;
  record = decoded.record;
  return true;
}

bool loadRecord(FixedBootControlStore& store, FixedBootRecord& out) {
  return store.load(out) == FixedStoreStatus::Ok;
}

void initializeManager(MemoryJournalFlash& flash,
                       FixedBootControlStore& store) {
  FixedBootRecord initial{};
  assert(store.initialize(initial) == FixedStoreStatus::Ok);
  bool second_slot_erased = false;
  assert(flash.isSlotErased(1, second_slot_erased) == StoreIoStatus::Ok);
  assert(second_slot_erased);
}

void requestProject(FixedBootControlStore& store, const char* project_id) {
  FixedBootRecord fixed{};
  assert(loadRecord(store, fixed));
  BootRecord dynamic = fromFixedBootRecord(fixed);
  Projects projects;
  assert(BootPolicy::requestLaunch(dynamic, project_id, projects) ==
         BootPolicyStatus::Ok);
  ++dynamic.sequence;
  assert(toFixedBootRecord(dynamic, fixed));
  assert(store.commit(fixed) == FixedStoreStatus::Ok);
}

HookResult runAfterInitModel(FixedBootControlStore& store,
                             OtaDataModel& ota) {
  FixedBootRecord current{};
  if (store.load(current) != FixedStoreStatus::Ok) {
    return ota.clearBoth() ? HookResult::ContinueToStockSelector
                           : HookResult::Reset;
  }

  if (current.phase == BootPhase::Requested) {
    const BootRecord dynamic = fromFixedBootRecord(current);
    BootRecord proposed{};
    Projects projects;
    const auto decision = BootPolicy::decide(dynamic, projects, proposed);
    if (decision.target != BootTarget::Project) {
      return ota.clearBoth() ? HookResult::ContinueToStockSelector
                             : HookResult::Reset;
    }

    if (!ota.clearBoth()) return HookResult::Reset;
    if (!ota.writeOta0Request()) {
      return ota.clearBoth() ? HookResult::ContinueToStockSelector
                             : HookResult::Reset;
    }

    FixedBootRecord running = current;
    if (!markRunning(running)) {
      return ota.clearBoth() ? HookResult::ContinueToStockSelector
                             : HookResult::Reset;
    }
    running.sequence = current.sequence + std::uint64_t{1};
    if (store.commit(running) != FixedStoreStatus::Ok) {
      // Never return to the stock selector with an OTA request unless RUNNING
      // is durable. If cleanup cannot be verified, stop this boot attempt.
      return ota.clearBoth() ? HookResult::ContinueToStockSelector
                             : HookResult::Reset;
    }
    return HookResult::ContinueToStockSelector;
  }

  if (current.phase == BootPhase::Running) {
    if (!ota.clearBoth()) return HookResult::Reset;
    FixedBootRecord returning = current;
    if (markReturnManager(returning)) {
      returning.sequence = current.sequence + std::uint64_t{1};
      // If this commit fails, the old RUNNING marker remains. OTA data is
      // already erased, so Factory is still the only stock boot target.
      (void)store.commit(returning);
    }
    return HookResult::ContinueToStockSelector;
  }

  return ota.clearBoth() ? HookResult::ContinueToStockSelector
                         : HookResult::Reset;
}

}  // namespace

int main() {
  // PENDING_VERIFY remains selectable when rollback is disabled, matching
  // the current OSPI/QSPI CI configuration.
  {
    OtaDataModel ota;
    ota.setPendingVerify();
    assert(ota.stockSelect() == OtaDataModel::Target::Ota0);
    assert(ota.state(0) == OtaState::PendingVerify);
  }

  // With rollback enabled, a previous unconfirmed PENDING_VERIFY entry is
  // marked ABORTED before selection and the one-slot layout falls back to Factory.
  {
    OtaDataModel ota;
    ota.setPendingVerify();
    assert(ota.stockSelect(true) == OtaDataModel::Target::Factory);
    assert(ota.state(0) == OtaState::Aborted);
  }

  // A NEW image becomes PENDING_VERIFY on first selection only when rollback
  // is enabled; on the next boot it is rejected if still unconfirmed.
  {
    OtaDataModel ota;
    assert(ota.writeOta0Request());
    assert(ota.stockSelect(true) == OtaDataModel::Target::Ota0);
    assert(ota.state(0) == OtaState::PendingVerify);
    assert(ota.stockSelect(true) == OtaDataModel::Target::Factory);
    assert(ota.state(0) == OtaState::Aborted);
  }

  // Normal hand-off using the actual CI default: rollback disabled.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    requestProject(store, "radio-a");
    OtaDataModel ota;
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    FixedBootRecord running{};
    assert(loadRecord(store, running));
    assert(running.phase == BootPhase::Running);
    assert(std::strcmp(running.running_project_id.data(), "radio-a") == 0);
    assert(ota.stockSelect(false) == OtaDataModel::Target::Ota0);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.allErased());
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);

    FixedBootRecord returning{};
    assert(loadRecord(store, returning));
    assert(returning.phase == BootPhase::ReturnManager);
    BootRecord reconciled = fromFixedBootRecord(returning);
    assert(BootPolicy::reconcilePreviousRun(
        reconciled, BootResetReason::Software));
    assert(reconciled.phase == BootPhase::Idle);
    assert(reconciled.last_known_good_project_id == "radio-a");
  }

  // Power loss/torn write while committing RUNNING: REQUESTED remains
  // authoritative, OTA metadata is cleaned, and the next boot retries.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    requestProject(store, "radio-a");
    OtaDataModel ota;
    flash.failNextWriteAfter(72);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.allErased());
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);
    FixedBootRecord requested{};
    assert(loadRecord(store, requested));
    assert(requested.phase == BootPhase::Requested);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.stockSelect(false) == OtaDataModel::Target::Ota0);
  }

  // Torn OTA metadata write is never allowed to reach the stock selector.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    requestProject(store, "radio-b");
    OtaDataModel ota;
    ota.tearNextWrite();
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.allErased());
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);
    FixedBootRecord requested{};
    assert(loadRecord(store, requested));
    assert(requested.phase == BootPhase::Requested);
  }

  // Partial erase across the two OTA sectors: do not continue to selection.
  // A subsequent reset retries the idempotent erase and returns to Factory.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    requestProject(store, "radio-a");
    OtaDataModel ota;
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    ota.setStaleSecondEntry();
    ota.failClearAfterSector(1);
    assert(runAfterInitModel(store, ota) == HookResult::Reset);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.allErased());
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);
  }

  // A failed RETURN_MANAGER commit is safe only because OTA erase completed.
  // RUNNING remains durable and the next reset repeats the return operation.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    requestProject(store, "radio-a");
    OtaDataModel ota;
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    flash.failNextWriteAfter(96);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.allErased());
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);
    FixedBootRecord still_running{};
    assert(loadRecord(store, still_running));
    assert(still_running.phase == BootPhase::Running);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    FixedBootRecord returned{};
    assert(loadRecord(store, returned));
    assert(returned.phase == BootPhase::ReturnManager);
  }

  // Invalid OTA0 image falls back to Factory. With only one OTA app slot,
  // there is no second installed project for ESP-IDF to launch accidentally.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    requestProject(store, "radio-b");
    OtaDataModel ota;
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.stockSelect(false, false) == OtaDataModel::Target::Factory);
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);
  }

  // Corrupt journal: clear stale OTA metadata and fail closed to Factory.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    flash.corruptBothRecords();
    OtaDataModel ota;
    ota.setStaleSecondEntry();
    assert(runAfterInitModel(store, ota) ==
           HookResult::ContinueToStockSelector);
    assert(ota.allErased());
    assert(ota.stockSelect(false) == OtaDataModel::Target::Factory);
  }

  // If cleanup itself cannot be verified, do not hand control to the stock
  // selector, which might otherwise consume stale or partially written OTA data.
  {
    MemoryJournalFlash flash;
    FixedBootControlStore store(flash);
    initializeManager(flash, store);
    flash.corruptBothRecords();
    OtaDataModel ota;
    ota.setStaleSecondEntry();
    ota.failClearAfterSector(0);
    assert(runAfterInitModel(store, ota) == HookResult::Reset);
  }

  std::cout << "BOOT HUB boot transaction simulation tests passed\n";
}
