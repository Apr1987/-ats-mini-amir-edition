#include "boot_control_store.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace amir::boot_hub;

constexpr std::size_t kFakeEraseSectorSize = 4096;

class FakeStorage final : public IBootRecordStorage {
 public:
  std::array<std::array<std::uint8_t, kBootRecordSize>, 2> slots{};
  std::array<std::array<std::uint8_t, kFakeEraseSectorSize - kBootRecordSize>, 2> tails{};
  bool fail_erase = false;
  bool fail_write = false;
  bool partial_write = false;
  bool corrupt_write = false;

  FakeStorage() {
    for (auto& slot : slots) slot.fill(0xFF);
    for (auto& tail : tails) tail.fill(0xFF);
  }
  StoreIoStatus readSlot(std::uint8_t slot, std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot > 1) return StoreIoStatus::Error;
    out = slots[slot];
    return StoreIoStatus::Ok;
  }
  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot > 1 || fail_erase) return StoreIoStatus::Error;
    slots[slot].fill(0xFF);
    tails[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }
  StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) override {
    if (slot > 1) return StoreIoStatus::Error;
    const bool record_erased = std::all_of(
        slots[slot].begin(), slots[slot].end(),
        [](std::uint8_t value) { return value == 0xFF; });
    const bool tail_erased = std::all_of(
        tails[slot].begin(), tails[slot].end(),
        [](std::uint8_t value) { return value == 0xFF; });
    out = record_erased && tail_erased;
    return StoreIoStatus::Ok;
  }
  StoreIoStatus writeSlot(std::uint8_t slot, const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot > 1 || fail_write) return StoreIoStatus::Error;
    if (partial_write) {
      std::copy_n(data.begin(), data.size() / 2, slots[slot].begin());
      return StoreIoStatus::Error;
    }
    slots[slot] = data;
    if (corrupt_write) slots[slot][24] ^= 0x20;
    return StoreIoStatus::Ok;
  }
};

static BootRecord record(std::uint64_t seq, const char* preferred) {
  BootRecord r;
  r.sequence = seq;
  r.preferred_project_id = preferred;
  return r;
}

int main() {
  FakeStorage blank;
  BootControlStore blank_store(blank);
  const auto initial = record(0, "factory");
  assert(blank_store.initialize(initial) == StoreStatus::Ok);
  BootRecord initialized;
  assert(blank_store.load(initialized) == StoreStatus::Ok);
  assert(initialized.sequence == 0 && initialized.preferred_project_id == "factory");
  assert(blank_store.initialize(initial) == StoreStatus::AlreadyInitialized);

  FakeStorage torn;
  torn.partial_write = true;
  BootControlStore torn_store(torn);
  assert(torn_store.initialize(initial) == StoreStatus::IoError);
  torn.partial_write = false;
  const auto torn_before = torn.slots[0];
  assert(torn_store.initialize(initial) == StoreStatus::NotBlank);
  assert(torn.slots[0] == torn_before);

  FakeStorage nonzero;
  BootControlStore nonzero_store(nonzero);
  assert(nonzero_store.initialize(record(1, "bad-sequence")) == StoreStatus::InvalidNextRecord);
  assert(nonzero.slots[0][0] == 0xFF);
  FakeStorage dirty;
  dirty.slots[1][0] = 0x00;
  BootControlStore dirty_store(dirty);
  assert(dirty_store.initialize(initial) == StoreStatus::NotBlank);
  assert(dirty.slots[1][0] == 0x00);

  FakeStorage dirty_tail;
  dirty_tail.tails[1].back() = 0x00;
  BootControlStore dirty_tail_store(dirty_tail);
  assert(dirty_tail_store.initialize(initial) == StoreStatus::NotBlank);

  FakeStorage init_corrupt;
  init_corrupt.corrupt_write = true;
  BootControlStore init_corrupt_store(init_corrupt);
  assert(init_corrupt_store.initialize(initial) == StoreStatus::ReadbackMismatch);

  FakeStorage hw;
  BootControlStore store(hw);
  BootRecord out;
  assert(store.load(out) == StoreStatus::NoValidRecord);

  assert(encodeBootRecord(record(10, "stable"), hw.slots[0]));
  std::uint8_t active = 99;
  assert(store.load(out, &active) == StoreStatus::Ok);
  assert(active == 0 && out.preferred_project_id == "stable");

  assert(store.commit(record(11, "candidate")) == StoreStatus::Ok);
  assert(store.load(out, &active) == StoreStatus::Ok);
  assert(active == 1 && out.preferred_project_id == "candidate");

  hw.fail_erase = true;
  assert(store.commit(record(12, "not-written")) == StoreStatus::IoError);
  hw.fail_erase = false;
  assert(store.load(out, &active) == StoreStatus::Ok);
  assert(active == 1 && out.preferred_project_id == "candidate");

  hw.corrupt_write = true;
  assert(store.commit(record(12, "corrupt")) == StoreStatus::ReadbackMismatch);
  hw.corrupt_write = false;
  assert(store.load(out, &active) == StoreStatus::Ok);
  assert(active == 1 && out.preferred_project_id == "candidate");

  assert(encodeBootRecord(record(4, "aa"), hw.slots[0]));
  assert(encodeBootRecord(record(4, "bb"), hw.slots[1]));
  assert(store.load(out) == StoreStatus::AmbiguousRecords);
  assert(store.commit(record(5, "must-not-overwrite")) == StoreStatus::AmbiguousRecords);

  // Sequence rollover is modular: UINT64_MAX -> 0 is the next sequence.
  hw.slots[0].fill(0xFF);
  hw.slots[1].fill(0xFF);
  assert(encodeBootRecord(record(std::numeric_limits<std::uint64_t>::max(), "last-valid"),
                           hw.slots[0]));
  const auto inactive_before = hw.slots[1];
  assert(store.commit(record(0, "wrapped")) == StoreStatus::Ok);
  assert(store.load(out, &active) == StoreStatus::Ok);
  assert(active == 1 && out.sequence == 0);
  assert(out.preferred_project_id == "wrapped");
  assert(hw.slots[1] != inactive_before);

  std::cout << "BOOT HUB redundant store tests passed\n";
}
