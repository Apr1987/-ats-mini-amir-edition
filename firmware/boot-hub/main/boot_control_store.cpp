#include "boot_control_store.hpp"

#include <limits>

namespace amir::boot_hub {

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
  // Never allow uint64 wraparound to turn the next sequence into zero.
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
  if (verified.status != RecordStatus::Valid || verified.record.sequence != next.sequence ||
      verified.record.preferred_project_id != next.preferred_project_id ||
      verified.record.last_known_good_project_id != next.last_known_good_project_id ||
      verified.record.launch_request_project_id != next.launch_request_project_id ||
      verified.record.running_project_id != next.running_project_id ||
      verified.record.consecutive_fault_count != next.consecutive_fault_count ||
      verified.record.fault_project_id != next.fault_project_id ||
      verified.record.unhealthy_project_id != next.unhealthy_project_id)
    return StoreStatus::ReadbackMismatch;
  return StoreStatus::Ok;
}

}  // namespace amir::boot_hub
