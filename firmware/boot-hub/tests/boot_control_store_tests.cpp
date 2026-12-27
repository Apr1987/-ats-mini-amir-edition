#include "boot_control_store.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace amir::boot_hub;

class FakeStorage final : public IBootRecordStorage {
 public:
  std::array<std::array<std::uint8_t, kBootRecordSize>, 2> slots{};
  bool fail_erase = false;
  bool fail_write = false;
  bool corrupt_write = false;

  FakeStorage() {
    for (auto& slot : slots) slot.fill(0xFF);
  }
  StoreIoStatus readSlot(std::uint8_t slot, std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot > 1) return StoreIoStatus::Error;
    out = slots[slot];
    return StoreIoStatus::Ok;
  }
  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot > 1 || fail_erase) return StoreIoStatus::Error;
    slots[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }
  StoreIoStatus writeSlot(std::uint8_t slot, const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot > 1 || fail_write) return StoreIoStatus::Error;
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

  assert(encodeBootRecord(record(4, "a"), hw.slots[0]));
  assert(encodeBootRecord(record(4, "b"), hw.slots[1]));
  assert(store.load(out) == StoreStatus::AmbiguousRecords);
  assert(store.commit(record(5, "must-not-overwrite")) == StoreStatus::AmbiguousRecords);

  // Sequence exhaustion must be rejected before erasing the inactive slot.
  hw.slots[0].fill(0xFF);
  hw.slots[1].fill(0xFF);
  assert(encodeBootRecord(record(std::numeric_limits<std::uint64_t>::max(), "last-valid"),
                           hw.slots[0]));
  const auto inactive_before = hw.slots[1];
  assert(store.commit(record(0, "wrapped")) == StoreStatus::InvalidNextRecord);
  assert(hw.slots[1] == inactive_before);
  assert(store.load(out, &active) == StoreStatus::Ok);
  assert(active == 0 && out.sequence == std::numeric_limits<std::uint64_t>::max());
  assert(out.preferred_project_id == "last-valid");

  std::cout << "BOOT HUB redundant store tests passed\n";
}
