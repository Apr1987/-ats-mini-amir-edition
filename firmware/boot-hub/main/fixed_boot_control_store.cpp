#include "fixed_boot_control_store.hpp"

#include <algorithm>

namespace amir::boot_hub {
namespace {

bool isErased(const std::array<std::uint8_t, kBootRecordSize>& bytes) noexcept {
  return std::all_of(bytes.begin(), bytes.end(),
                     [](std::uint8_t value) { return value == 0xFF; });
}

bool sameRecord(const FixedBootRecord& a,
                const FixedBootRecord& b) noexcept {
  return a.sequence == b.sequence && a.phase == b.phase &&
         a.launch_slot == b.launch_slot &&
         a.preferred_project_id == b.preferred_project_id &&
         a.last_known_good_project_id == b.last_known_good_project_id &&
         a.launch_request_project_id == b.launch_request_project_id &&
         a.running_project_id == b.running_project_id &&
         a.consecutive_fault_count == b.consecutive_fault_count &&
         a.fault_project_id == b.fault_project_id &&
         a.unhealthy_project_id == b.unhealthy_project_id;
}

}  // namespace

FixedStoreStatus FixedBootControlStore::readBoth(
    DecodedSlots& decoded, RawSlots& raw) noexcept {
  for (std::uint8_t slot = 0; slot < 2; ++slot) {
    if (storage_.readSlot(slot, raw[slot]) != StoreIoStatus::Ok)
      return FixedStoreStatus::IoError;
    decoded[slot] =
        decodeFixedBootRecord(raw[slot].data(), raw[slot].size());
  }
  return FixedStoreStatus::Ok;
}

FixedStoreStatus FixedBootControlStore::load(
    FixedBootRecord& out, std::uint8_t* active_slot) noexcept {
  DecodedSlots decoded{};
  RawSlots raw{};
  const auto io = readBoth(decoded, raw);
  if (io != FixedStoreStatus::Ok) return io;

  const auto choice = chooseFixedBootRecord(decoded[0], decoded[1]);
  if (choice == FixedRecordChoice::None) {
    const bool any_valid =
        decoded[0].status == FixedRecordStatus::Valid ||
        decoded[1].status == FixedRecordStatus::Valid;
    return any_valid ? FixedStoreStatus::AmbiguousRecords
                     : FixedStoreStatus::NoValidRecord;
  }

  const std::uint8_t slot =
      choice == FixedRecordChoice::First ? 0u : 1u;
  out = decoded[slot].record;
  if (active_slot != nullptr) *active_slot = slot;
  return FixedStoreStatus::Ok;
}

FixedStoreStatus FixedBootControlStore::initialize(
    const FixedBootRecord& initial) noexcept {
  DecodedSlots decoded{};
  RawSlots raw{};
  const auto io = readBoth(decoded, raw);
  if (io != FixedStoreStatus::Ok) return io;

  const auto choice = chooseFixedBootRecord(decoded[0], decoded[1]);
  const bool any_valid =
      decoded[0].status == FixedRecordStatus::Valid ||
      decoded[1].status == FixedRecordStatus::Valid;
  if (choice != FixedRecordChoice::None)
    return FixedStoreStatus::AlreadyInitialized;
  if (any_valid) return FixedStoreStatus::AmbiguousRecords;
  if (!isErased(raw[0]) || !isErased(raw[1]))
    return FixedStoreStatus::NotBlank;
  if (initial.sequence != 0)
    return FixedStoreStatus::InvalidNextRecord;

  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(initial, bytes))
    return FixedStoreStatus::InvalidNextRecord;

  // Slot zero is blank already. Bootstrap must never erase existing evidence.
  if (storage_.writeSlot(0, bytes) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;

  std::array<std::uint8_t, kBootRecordSize> readback{};
  if (storage_.readSlot(0, readback) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;
  const auto verified =
      decodeFixedBootRecord(readback.data(), readback.size());
  if (verified.status != FixedRecordStatus::Valid ||
      !sameRecord(verified.record, initial))
    return FixedStoreStatus::ReadbackMismatch;
  return FixedStoreStatus::Ok;
}

FixedStoreStatus FixedBootControlStore::commit(
    const FixedBootRecord& next) noexcept {
  DecodedSlots decoded{};
  RawSlots raw{};
  const auto io = readBoth(decoded, raw);
  if (io != FixedStoreStatus::Ok) return io;

  const auto choice = chooseFixedBootRecord(decoded[0], decoded[1]);
  if (choice == FixedRecordChoice::None) {
    const bool any_valid =
        decoded[0].status == FixedRecordStatus::Valid ||
        decoded[1].status == FixedRecordStatus::Valid;
    return any_valid ? FixedStoreStatus::AmbiguousRecords
                     : FixedStoreStatus::NoValidRecord;
  }

  const std::uint8_t active =
      choice == FixedRecordChoice::First ? 0u : 1u;
  const std::uint8_t target = static_cast<std::uint8_t>(1u - active);
  const auto current_sequence = decoded[active].record.sequence;
  // Unsigned arithmetic intentionally permits UINT64_MAX -> 0 rollover.
  if (next.sequence != current_sequence + std::uint64_t{1})
    return FixedStoreStatus::InvalidNextRecord;

  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(next, bytes))
    return FixedStoreStatus::InvalidNextRecord;

  // Erase/write only the inactive slot. The active record remains recoverable
  // if power is lost or the flash adapter reports a partial write.
  if (storage_.eraseSlot(target) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;
  if (storage_.writeSlot(target, bytes) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;

  std::array<std::uint8_t, kBootRecordSize> readback{};
  if (storage_.readSlot(target, readback) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;
  const auto verified =
      decodeFixedBootRecord(readback.data(), readback.size());
  if (verified.status != FixedRecordStatus::Valid ||
      !sameRecord(verified.record, next))
    return FixedStoreStatus::ReadbackMismatch;
  return FixedStoreStatus::Ok;
}

}  // namespace amir::boot_hub
