#include "fixed_boot_control_store.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

using namespace amir::boot_hub;

namespace {

constexpr std::size_t kFakeEraseSectorSize = 4096;

class FakeStorage final : public IBootRecordStorage {
 public:
  FakeStorage() {
    for (auto& slot : slots_) slot.fill(0xFF);
  }

  StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    std::copy_n(slots_[slot].begin(), kBootRecordSize, out.begin());
    return StoreIoStatus::Ok;
  }

  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    if (fail_erase_) {
      const auto count = std::min(partial_erase_bytes_, kFakeEraseSectorSize);
      std::fill_n(slots_[slot].begin(), count, 0xFF);
      fail_erase_ = false;
      return StoreIoStatus::Error;
    }
    slots_[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }

  StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) override {
    if (slot >= slots_.size() || fail_blank_check_) {
      fail_blank_check_ = false;
      return StoreIoStatus::Error;
    }
    out = std::all_of(slots_[slot].begin(), slots_[slot].end(),
                      [](std::uint8_t value) { return value == 0xFF; });
    return StoreIoStatus::Ok;
  }

  StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    const auto count = partial_write_enabled_
                           ? std::min(partial_write_bytes_, kBootRecordSize)
                           : kBootRecordSize;
    partial_write_enabled_ = false;
    for (std::size_t i = 0; i < count; ++i) {
      if ((slots_[slot][i] & data[i]) != data[i])
        return StoreIoStatus::Error;  // Flash cannot program 0 bits back to 1.
      slots_[slot][i] &= data[i];
    }
    if (count != kBootRecordSize) return StoreIoStatus::Error;
    if (corrupt_next_write_) {
      corrupt_next_write_ = false;
      slots_[slot][24] ^= 0x01;
    }
    return StoreIoStatus::Ok;
  }

  void failNextWriteAfter(std::size_t bytes) {
    partial_write_bytes_ = bytes;
    partial_write_enabled_ = true;
  }
  void failNextEraseAfter(std::size_t bytes) {
    partial_erase_bytes_ = bytes;
    fail_erase_ = true;
  }
  void corruptNextWrite() { corrupt_next_write_ = true; }
  void failNextBlankCheck() { fail_blank_check_ = true; }
  void dirtyAt(std::uint8_t slot, std::size_t offset) {
    assert(slot < slots_.size() && offset < kFakeEraseSectorSize);
    slots_[slot][offset] = 0x00;
  }
  void programRawRecord(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) {
    assert(slot < slots_.size());
    for (std::size_t i = 0; i < kBootRecordSize; ++i)
      slots_[slot][i] &= data[i];
  }

 private:
  std::array<std::array<std::uint8_t, kFakeEraseSectorSize>, 2> slots_{};
  std::size_t partial_write_bytes_ = 0;
  std::size_t partial_erase_bytes_ = 0;
  bool partial_write_enabled_ = false;
  bool fail_erase_ = false;
  bool corrupt_next_write_ = false;
  bool fail_blank_check_ = false;
};


bool markRunning(FixedBootRecord& value) {
  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(value, bytes)) return false;
  amir_boot_record_wire_t wire{};
  if (amir_boot_record_wire_decode(bytes.data(), bytes.size(), &wire) != AMIR_BOOT_WIRE_OK) return false;
  if (amir_boot_record_mark_running(&wire) != AMIR_BOOT_WIRE_OK) return false;
  if (amir_boot_record_wire_encode(&wire, bytes.data()) != AMIR_BOOT_WIRE_OK) return false;
  const auto decoded = decodeFixedBootRecord(bytes.data(), bytes.size());
  if (decoded.status != FixedRecordStatus::Valid) return false;
  value = decoded.record;
  return true;
}

bool markReturnManager(FixedBootRecord& value) {
  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(value, bytes)) return false;
  amir_boot_record_wire_t wire{};
  if (amir_boot_record_wire_decode(bytes.data(), bytes.size(), &wire) != AMIR_BOOT_WIRE_OK) return false;
  if (amir_boot_record_mark_return_manager(&wire) != AMIR_BOOT_WIRE_OK) return false;
  if (amir_boot_record_wire_encode(&wire, bytes.data()) != AMIR_BOOT_WIRE_OK) return false;
  const auto decoded = decodeFixedBootRecord(bytes.data(), bytes.size());
  if (decoded.status != FixedRecordStatus::Valid) return false;
  value = decoded.record;
  return true;
}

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
  // The fixed-record selector compares logical fields directly and does not
  // construct temporary wire records.
  DecodedFixedBootRecord choice_a{};
  DecodedFixedBootRecord choice_b{};
  choice_a.status = FixedRecordStatus::Valid;
  choice_b.status = FixedRecordStatus::Valid;
  choice_a.record = record(10u, "same-project");
  choice_b.record = record(9u, "same-project");
  assert(chooseFixedBootRecord(choice_a, choice_b) == FixedRecordChoice::First);

  choice_b = choice_a;
  assert(chooseFixedBootRecord(choice_a, choice_b) == FixedRecordChoice::First);
  setId(choice_b.record.preferred_project_id, "different");
  assert(chooseFixedBootRecord(choice_a, choice_b) == FixedRecordChoice::None);

  choice_a.record = record(0u, "wrapped");
  choice_b.record = record(UINT64_MAX, "older");
  assert(chooseFixedBootRecord(choice_a, choice_b) == FixedRecordChoice::First);

  choice_b.record = record(choice_a.record.sequence + (UINT64_C(1) << 63),
                           "ambiguous");
  assert(chooseFixedBootRecord(choice_a, choice_b) == FixedRecordChoice::None);

  choice_a.status = FixedRecordStatus::BadCrc;
  assert(chooseFixedBootRecord(choice_a, choice_b) == FixedRecordChoice::Second);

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

  // Sweep every possible torn-write prefix of the 224-byte record. The
  // active copy must remain valid, and a complete retry must succeed.
  for (std::size_t cut = 0; cut < kBootRecordSize; ++cut) {
    FakeStorage cut_storage;
    FixedBootControlStore cut_store(cut_storage);
    assert(cut_store.initialize(initial) == FixedStoreStatus::Ok);
    assert(cut_store.commit(first) == FixedStoreStatus::Ok);
    cut_storage.failNextWriteAfter(cut);
    assert(cut_store.commit(interrupted) == FixedStoreStatus::IoError);
    assert(cut_store.load(loaded, &active) == FixedStoreStatus::Ok);
    assert(loaded.sequence == 1);
    assert(active == 1);
    assert(cut_store.commit(interrupted) == FixedStoreStatus::Ok);
    assert(cut_store.load(loaded, &active) == FixedStoreStatus::Ok);
    assert(loaded.sequence == 2);
    assert(active == 0);
  }

  // A torn erase may leave any prefix erased. It must never damage the
  // active sector; retrying the erase/write transaction must recover.
  constexpr std::array<std::size_t, 5> kEraseCuts = {
      0, 1, 80, kFakeEraseSectorSize / 2, kFakeEraseSectorSize - 1};
  for (const auto cut : kEraseCuts) {
    FakeStorage cut_storage;
    FixedBootControlStore cut_store(cut_storage);
    assert(cut_store.initialize(initial) == FixedStoreStatus::Ok);
    assert(cut_store.commit(first) == FixedStoreStatus::Ok);
    cut_storage.failNextEraseAfter(cut);
    assert(cut_store.commit(interrupted) == FixedStoreStatus::IoError);
    assert(cut_store.load(loaded, &active) == FixedStoreStatus::Ok);
    assert(loaded.sequence == 1);
    assert(active == 1);
    assert(cut_store.commit(interrupted) == FixedStoreStatus::Ok);
    assert(cut_store.load(loaded, &active) == FixedStoreStatus::Ok);
    assert(loaded.sequence == 2);
    assert(active == 0);
  }

  const auto skipped = record(4, "radio-skip");
  assert(store.commit(skipped) == FixedStoreStatus::InvalidNextRecord);

  const auto mismatch = record(3, "radio-mismatch");
  storage.corruptNextWrite();
  assert(store.commit(mismatch) == FixedStoreStatus::ReadbackMismatch);
  assert(store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 2);

  FakeStorage dirty_storage;
  dirty_storage.dirtyAt(0, 0);
  FixedBootControlStore dirty_store(dirty_storage);
  assert(dirty_store.initialize(initial) == FixedStoreStatus::NotBlank);
  assert(dirty_store.load(loaded) == FixedStoreStatus::NoValidRecord);

  // A non-erased byte outside the 224-byte record still blocks bootstrap.
  FakeStorage dirty_tail_storage;
  dirty_tail_storage.dirtyAt(1, kFakeEraseSectorSize - 1);
  FixedBootControlStore dirty_tail_store(dirty_tail_storage);
  assert(dirty_tail_store.initialize(initial) == FixedStoreStatus::NotBlank);

  FakeStorage blank_check_error_storage;
  blank_check_error_storage.failNextBlankCheck();
  FixedBootControlStore blank_check_error_store(blank_check_error_storage);
  assert(blank_check_error_store.initialize(initial) == FixedStoreStatus::IoError);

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
  std::array<std::uint8_t, kBootRecordSize> last_bytes{};
  assert(encodeFixedBootRecord(last, last_bytes));
  wrap_storage.programRawRecord(0, last_bytes);
  FixedBootControlStore wrap_store(wrap_storage);
  auto wrapped = record(0, "wrapped");
  assert(wrap_store.commit(wrapped) == FixedStoreStatus::Ok);
  assert(wrap_store.load(loaded, &active) == FixedStoreStatus::Ok);
  assert(loaded.sequence == 0);
  assert(active == 1);
  assert(loaded.preferred_project_id == wrapped.preferred_project_id);


  // Full transaction with store reconstruction at each reboot boundary.
  {
    FakeStorage transaction_storage;
    FixedBootControlStore manager(transaction_storage);
    const auto idle = record(0, "amir-edition");
    assert(manager.initialize(idle) == FixedStoreStatus::Ok);

    auto requested = idle;
    requested.sequence = 1;
    requested.phase = BootPhase::Requested;
    requested.launch_slot = kBootLaunchSlotPrimary;
    setId(requested.launch_request_project_id, "radio-next");
    assert(manager.commit(requested) == FixedStoreStatus::Ok);

    FixedBootControlStore reboot_after_request(transaction_storage);
    FixedBootRecord persisted{};
    assert(reboot_after_request.load(persisted) == FixedStoreStatus::Ok);
    assert(persisted.phase == BootPhase::Requested);

    auto running = persisted;
    assert(markRunning(running));
    running.sequence = persisted.sequence + 1;
    assert(reboot_after_request.commit(running) == FixedStoreStatus::Ok);

    FixedBootControlStore reboot_after_launch(transaction_storage);
    assert(reboot_after_launch.load(persisted) == FixedStoreStatus::Ok);
    assert(persisted.phase == BootPhase::Running);
    assert(persisted.launch_request_project_id[0] == '\0');
    assert(persisted.running_project_id == requested.launch_request_project_id);
    assert(!markRunning(persisted));  // A one-shot request cannot be consumed twice.

    auto returned = persisted;
    assert(markReturnManager(returned));
    returned.sequence = persisted.sequence + 1;
    assert(reboot_after_launch.commit(returned) == FixedStoreStatus::Ok);

    FixedBootControlStore reboot_after_return(transaction_storage);
    assert(reboot_after_return.load(persisted) == FixedStoreStatus::Ok);
    assert(persisted.phase == BootPhase::ReturnManager);
    assert(persisted.launch_slot == kBootLaunchSlotEmpty);
    assert(persisted.running_project_id == returned.running_project_id);
    assert(!markRunning(persisted));
    assert(!markReturnManager(persisted));

    // Sweep torn writes while consuming REQUESTED. After every simulated
    // reboot, either the old REQUESTED copy or the new RUNNING copy is valid.
    for (std::size_t cut = 0; cut < kBootRecordSize; ++cut) {
      FakeStorage cut_storage;
      FixedBootControlStore setup(cut_storage);
      assert(setup.initialize(idle) == FixedStoreStatus::Ok);
      assert(setup.commit(requested) == FixedStoreStatus::Ok);
      cut_storage.failNextWriteAfter(cut);
      assert(setup.commit(running) == FixedStoreStatus::IoError);

      FixedBootControlStore rebooted(cut_storage);
      FixedBootRecord recovered{};
      assert(rebooted.load(recovered) == FixedStoreStatus::Ok);
      assert(recovered.sequence == requested.sequence);
      assert(recovered.phase == BootPhase::Requested);
      assert(recovered.launch_request_project_id == requested.launch_request_project_id);
      assert(rebooted.commit(running) == FixedStoreStatus::Ok);
      FixedBootControlStore verified(cut_storage);
      assert(verified.load(recovered) == FixedStoreStatus::Ok);
      assert(recovered.sequence == running.sequence);
      assert(recovered.phase == BootPhase::Running);
      assert(recovered.running_project_id == requested.launch_request_project_id);
    }

    // Sweep torn writes while returning to the manager. RUNNING remains
    // durable until the complete RETURN_MANAGER record is committed.
    for (std::size_t cut = 0; cut < kBootRecordSize; ++cut) {
      FakeStorage cut_storage;
      FixedBootControlStore setup(cut_storage);
      assert(setup.initialize(idle) == FixedStoreStatus::Ok);
      assert(setup.commit(requested) == FixedStoreStatus::Ok);
      assert(setup.commit(running) == FixedStoreStatus::Ok);
      cut_storage.failNextWriteAfter(cut);
      assert(setup.commit(returned) == FixedStoreStatus::IoError);

      FixedBootControlStore rebooted(cut_storage);
      FixedBootRecord recovered{};
      assert(rebooted.load(recovered) == FixedStoreStatus::Ok);
      assert(recovered.sequence == running.sequence);
      assert(recovered.phase == BootPhase::Running);
      assert(recovered.running_project_id == running.running_project_id);
      assert(rebooted.commit(returned) == FixedStoreStatus::Ok);
      FixedBootControlStore verified(cut_storage);
      assert(verified.load(recovered) == FixedStoreStatus::Ok);
      assert(recovered.sequence == returned.sequence);
      assert(recovered.phase == BootPhase::ReturnManager);
      assert(recovered.launch_slot == kBootLaunchSlotEmpty);
    }
  }

  std::cout << "BOOT HUB fixed boot control store tests passed\n";
}
