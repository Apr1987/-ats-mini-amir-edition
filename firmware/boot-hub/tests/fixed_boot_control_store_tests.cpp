#include "fixed_boot_control_store.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

using namespace amir::boot_hub;

namespace {

class FakeStorage final : public IBootRecordStorage {
 public:
  FakeStorage() {
    for (auto& slot : slots_) slot.fill(0xFF);
  }

  StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    out = slots_[slot];
    return StoreIoStatus::Ok;
  }

  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    slots_[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }

  StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    if (partial_write_bytes_ != 0) {
      const auto count = partial_write_bytes_;
      partial_write_bytes_ = 0;
      for (std::size_t i = 0; i < count; ++i) slots_[slot][i] = data[i];
      return StoreIoStatus::Error;
    }
    slots_[slot] = data;
    if (corrupt_next_write_) {
      corrupt_next_write_ = false;
      slots_[slot][24] ^= 0x01;
    }
    return StoreIoStatus::Ok;
  }

  void failNextWriteAfter(std::size_t bytes) { partial_write_bytes_ = bytes; }
  void corruptNextWrite() { corrupt_next_write_ = true; }
  void dirty(std::uint8_t slot) { slots_[slot][0] = 0x00; }
  std::array<std::uint8_t, kBootRecordSize>& raw(std::uint8_t slot) {
    return slots_[slot];
  }

 private:
  std::array<std::array<std::uint8_t, kBootRecordSize>, 2> slots_{};
  std::size_t partial_write_bytes_ = 0;
  bool corrupt_next_write_ = false;
};

void setId(std::array<char, kProjectIdCapacity>& out, const char* value) {
  out.fill('\0');
  const auto length = std::strlen(value);
  assert(length < out.size());
  std::memcpy(out.data(), value, length);
}

FixedBootRecord record(std::uint64_t sequence, const char* project) {
  FixedBootRecord value{};
  value.sequence = sequence;
  setId(value.preferred_project_id, project);
  setId(value.last_known_good_project_id, project);
  return value;
}

}  // namespace

int main() {
  FakeStorage storage;
  FixedBootControlStore store(storage);
  FixedBootRecord loaded{};

  const auto initial = record(0, "amir-edition");
  assert(store.initialize(initial) == FixedStoreStatus::Ok);
  assert(store.initialize(initial) == FixedStoreStatus::AlreadyInitialized);
  assert(store.load(loaded) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 0);
  assert(loaded.preferred_project_id == initial.preferred_project_id);

  const auto first = record(1, "radio-stable");
  assert(store.commit(first) == FixedStoreStatus::Ok);
  std::uint8_t active = 0xFF;
  assert(store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 1);
  assert(active == 1);

  const auto interrupted = record(2, "radio-next");
  storage.failNextWriteAfter(80);
  assert(store.commit(interrupted) == FixedStoreStatus::IoError);
  assert(store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 1);
  assert(active == 1);

  // A retry after a torn inactive-slot write must safely recover.
  assert(store.commit(interrupted) == FixedStoreStatus::Ok);
  assert(store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 2);
  assert(active == 0);

  const auto skipped = record(4, "radio-skip");
  assert(store.commit(skipped) == FixedStoreStatus::InvalidNextRecord);

  const auto mismatch = record(3, "radio-mismatch");
  storage.corruptNextWrite();
  assert(store.commit(mismatch) == FixedStoreStatus::ReadbackMismatch);
  assert(store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 2);

  FakeStorage dirty_storage;
  dirty_storage.dirty(0);
  FixedBootControlStore dirty_store(dirty_storage);
  assert(dirty_store.initialize(initial) == FixedStoreStatus::NotBlank);
  assert(dirty_store.load(loaded) == FixedStoreStatus::NoValidRecord);

  FakeStorage invalid_storage;
  FixedBootControlStore invalid_store(invalid_storage);
  auto invalid_initial = record(1, "bad-sequence");
  assert(invalid_store.initialize(invalid_initial) ==
         FixedStoreStatus::InvalidNextRecord);

  FakeStorage invalid_id_storage;
  FixedBootControlStore invalid_id_store(invalid_id_storage);
  auto invalid_id = initial;
  invalid_id.preferred_project_id.fill('x');
  assert(invalid_id_store.initialize(invalid_id) ==
         FixedStoreStatus::InvalidNextRecord);

  FakeStorage wrap_storage;
  auto last = record(UINT64_MAX, "last-valid");
  assert(encodeFixedBootRecord(last, wrap_storage.raw(0)));
  FixedBootControlStore wrap_store(wrap_storage);
  auto wrapped = record(0, "wrapped");
  assert(wrap_store.commit(wrapped) == FixedStoreStatus::Ok);
  assert(wrap_store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 0);
  assert(active == 1);
  assert(loaded.preferred_project_id == wrapped.preferred_project_id);

  std::cout << "BOOT HUB fixed boot control store tests passed\n";
}
