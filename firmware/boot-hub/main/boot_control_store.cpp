#include "boot_control_store.hpp"

#include <algorithm>
#include <limits>

namespace amir::boot_hub {
namespace {
bool sameRecord(const BootRecord& a, const BootRecord& b) {
  return a.sequence == b.sequence &&
         a.preferred_project_id == b.preferred_project_id &&
         a.last_known_good_project_id == b.last_known_good_project_id &&
         a.launch_request_project_id == b.launch_request_project_id &&
         a.running_project_id == b.running_project_id &&
         a.consecutive_fault_count == b.consecutive_fault_count &&
         a.fault_project_id == b.fault_project_id &&
         a.unhealthy_project_id == b.unhealthy_project_id;
}
bool isErased(const std::array<std::uint8_t, kBootRecordSize>& bytes) {
  return std::all_of(bytes.begin(), bytes.end(),
                     [](std::uint8_t value) { return value == 0xFF; });
}
}  // namespace

StoreStatus BootControlStore::readBoth(
    std::array<DecodedBootRecord, 2>& decoded,
    std::array<std::array<std::uint8_t, kBootRecordSize>, 2>& raw) {
  for (std::uint8_t slot = 0; slot < 2; ++slot) {
    if (storage_.readSlot(slot, raw[slot]) != StoreIoStatus::Ok) return StoreStatus::IoError;
    decoded[slot] = decodeBootRecord(raw[slot].data(), raw[slot].size());
  }
  return StoreStatus::Ok;
}

StoreStatus BootControlStore::load(BootRecord& out, std::uint8_t* active_slot) {
  std::array<DecodedBootRecord, 2> decoded;
  std::array<std::array<std::uint8_t, kBootRecordSize>, 2> raw{};
  const auto io = readBoth(decoded, raw);
  if (io != StoreStatus::Ok) return io;
  const auto choice = chooseBootRecord(decoded[0], decoded[1]);
  if (choice == RecordChoice::None) {
    const bool any_valid = decoded[0].status == RecordStatus::Valid ||
                           decoded[1].status == RecordStatus::Valid;
    return any_valid ? StoreStatus::AmbiguousRecords : StoreStatus::NoValidRecord;
  }
  const auto slot = choice == RecordChoice::First ? 0u : 1u;
  out = decoded[slot].record;
  if (active_slot != nullptr) *active_slot = static_cast<std::uint8_t>(slot);
  return StoreStatus::Ok;
}

StoreStatus BootControlStore::initialize(const BootRecord& initial) {
  std::array<DecodedBootRecord, 2> decoded;
  std::array<std::array<std::uint8_t, kBootRecordSize>, 2> raw{};
  const auto io = readBoth(decoded, raw);
  if (io != StoreStatus::Ok) return io;

  const auto choice = chooseBootRecord(decoded[0], decoded[1]);
  const bool any_valid = decoded[0].status == RecordStatus::Valid ||
                         decoded[1].status == RecordStatus::Valid;
  if (choice != RecordChoice::None) return StoreStatus::AlreadyInitialized;
  if (any_valid) return StoreStatus::AmbiguousRecords;
  if (!isErased(raw[0]) || !isErased(raw[1])) return StoreStatus::NotBlank;
  if (initial.sequence != 0) return StoreStatus::InvalidNextRecord;

  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeBootRecord(initial, bytes)) return StoreStatus::InvalidNextRecord;

  // Slot zero is already erased. Never erase it during bootstrap.
  if (storage_.writeSlot(0, bytes) != StoreIoStatus::Ok) return StoreStatus::IoError;

  std::array<std::uint8_t, kBootRecordSize> readback{};
  if (storage_.readSlot(0, readback) != StoreIoStatus::Ok) return StoreStatus::IoError;
  const auto verified = decodeBootRecord(readback.data(), readback.size());
  if (verified.status != RecordStatus::Valid || !sameRecord(verified.record, initial))
    return StoreStatus::ReadbackMismatch;
  return StoreStatus::Ok;
}

StoreStatus BootControlStore::commit(const BootRecord& next) {
  std::array<DecodedBootRecord, 2> decoded;
  std::array<std::array<std::uint8_t, kBootRecordSize>, 2> raw{};
  const auto io = readBoth(decoded, raw);
  if (io != StoreStatus::Ok) return io;
  const auto choice = chooseBootRecord(decoded[0], decoded[1]);
  if (choice == RecordChoice::None) {
    const bool any_valid = decoded[0].status == RecordStatus::Valid ||
                           decoded[1].status == RecordStatus::Valid;
    return any_valid ? StoreStatus::AmbiguousRecords : StoreStatus::NoValidRecord;
  }

  const auto active = choice == RecordChoice::First ? 0u : 1u;
  const auto target = static_cast<std::uint8_t>(1u - active);
  const auto current_sequence = decoded[active].record.sequence;
  if (current_sequence == std::numeric_limits<std::uint64_t>::max() ||
      next.sequence != current_sequence + std::uint64_t{1}) {
    return StoreStatus::InvalidNextRecord;
  }

  std::array<std::uint8_t, kBootRecordSize> bytes{};
  if (!encodeBootRecord(next, bytes)) return StoreStatus::InvalidNextRecord;
  if (storage_.eraseSlot(target) != StoreIoStatus::Ok) return StoreStatus::IoError;
  if (storage_.writeSlot(target, bytes) != StoreIoStatus::Ok) return StoreStatus::IoError;

  std::array<std::uint8_t, kBootRecordSize> readback{};
  if (storage_.readSlot(target, readback) != StoreIoStatus::Ok) return StoreStatus::IoError;
  const auto verified = decodeBootRecord(readback.data(), readback.size());
  if (verified.status != RecordStatus::Valid || !sameRecord(verified.record, next))
    return StoreStatus::ReadbackMismatch;
  return StoreStatus::Ok;
}
}  // namespace amir::boot_hub
