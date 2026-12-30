#include "fixed_boot_control_store.hpp"

#include <cstring>

namespace amir::boot_hub {

FixedStoreStatus FixedBootControlStore::readBoth(
    DecodedSlots& decoded) noexcept {
  // Decode one slot at a time; retaining both raw copies wastes stack because
  // callers only need the validated logical records.
  std::array<std::uint8_t, kBootRecordSize> raw{};
  for (std::uint8_t slot = 0; slot < 2; ++slot) {
    if (storage_.readSlot(slot, raw) != StoreIoStatus::Ok)
      return FixedStoreStatus::IoError;
    decoded[slot] = decodeFixedBootRecord(raw.data(), raw.size());
  }
  return FixedStoreStatus::Ok;
}

FixedStoreStatus FixedBootControlStore::load(
    FixedBootRecord& out, std::uint8_t* active_slot) noexcept {
  DecodedSlots decoded{};
  const auto io = readBoth(decoded);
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
  const auto io = readBoth(decoded);
  if (io != FixedStoreStatus::Ok) return io;

  const auto choice = chooseFixedBootRecord(decoded[0], decoded[1]);
  const bool any_valid =
      decoded[0].status == FixedRecordStatus::Valid ||
      decoded[1].status == FixedRecordStatus::Valid;
  if (choice != FixedRecordChoice::None)
    return FixedStoreStatus::AlreadyInitialized;
  if (any_valid) return FixedStoreStatus::AmbiguousRecords;
  for (std::uint8_t slot = 0; slot < 2; ++slot) {
    bool erased = false;
    if (storage_.isSlotErased(slot, erased) != StoreIoStatus::Ok)
      return FixedStoreStatus::IoError;
    if (!erased) return FixedStoreStatus::NotBlank;
  }
  if (initial.sequence != 0)
    return FixedStoreStatus::InvalidNextRecord;

  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeFixedBootRecord(initial, bytes))
    return FixedStoreStatus::InvalidNextRecord;

  // Slot zero is blank already. Bootstrap must never erase existing evidence.
  if (storage_.writeSlot(0, bytes) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;

  // Reuse the encoded buffer for read-back instead of keeping a second
  // 224-byte array live on the boot-critical stack.
  if (storage_.readSlot(0, bytes) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;
  const auto verified = decodeFixedBootRecord(bytes.data(), bytes.size());
  if (verified.status != FixedRecordStatus::Valid ||
      !sameFixedBootRecord(verified.record, initial))
    return FixedStoreStatus::ReadbackMismatch;
  return FixedStoreStatus::Ok;
}

FixedStoreStatus FixedBootControlStore::commit(
    const FixedBootRecord& next) noexcept {
  DecodedSlots decoded{};
  const auto io = readBoth(decoded);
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

  // Reuse the encoded buffer for read-back to avoid another 224-byte
  // temporary on this boot-critical path.
  if (storage_.readSlot(target, bytes) != StoreIoStatus::Ok)
    return FixedStoreStatus::IoError;
  const auto verified = decodeFixedBootRecord(bytes.data(), bytes.size());
  if (verified.status != FixedRecordStatus::Valid ||
      !sameFixedBootRecord(verified.record, next))
    return FixedStoreStatus::ReadbackMismatch;
  return FixedStoreStatus::Ok;
}

}  // namespace amir::boot_hub
