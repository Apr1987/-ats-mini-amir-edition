#include "boot_record_fixed.hpp"

#include "boot_record_wire.h"

#include <cstring>
#include <type_traits>

namespace amir::boot_hub {
namespace {

static_assert(std::is_trivially_copyable<FixedBootRecord>::value,
              "Bootloader record must remain trivially copyable");
static_assert(kBootRecordSize == AMIR_BOOT_RECORD_WIRE_SIZE,
              "Storage size must match the shared wire codec");

void toWire(const FixedBootRecord& source,
            amir_boot_record_wire_t& target) noexcept {
  target.sequence = source.sequence;
  target.phase = static_cast<std::uint8_t>(source.phase);
  target.launch_slot = source.launch_slot;
  std::memcpy(target.preferred_project_id, source.preferred_project_id.data(),
              kProjectIdCapacity);
  std::memcpy(target.last_known_good_project_id,
              source.last_known_good_project_id.data(), kProjectIdCapacity);
  std::memcpy(target.launch_request_project_id,
              source.launch_request_project_id.data(), kProjectIdCapacity);
  std::memcpy(target.running_project_id, source.running_project_id.data(),
              kProjectIdCapacity);
  std::memcpy(target.fault_project_id, source.fault_project_id.data(),
              kProjectIdCapacity);
  std::memcpy(target.unhealthy_project_id, source.unhealthy_project_id.data(),
              kProjectIdCapacity);
  target.consecutive_fault_count = source.consecutive_fault_count;
}

void fromWire(const amir_boot_record_wire_t& source,
              FixedBootRecord& target) noexcept {
  target.sequence = source.sequence;
  target.phase = static_cast<BootPhase>(source.phase);
  target.launch_slot = source.launch_slot;
  std::memcpy(target.preferred_project_id.data(), source.preferred_project_id,
              kProjectIdCapacity);
  std::memcpy(target.last_known_good_project_id.data(),
              source.last_known_good_project_id, kProjectIdCapacity);
  std::memcpy(target.launch_request_project_id.data(),
              source.launch_request_project_id, kProjectIdCapacity);
  std::memcpy(target.running_project_id.data(), source.running_project_id,
              kProjectIdCapacity);
  std::memcpy(target.fault_project_id.data(), source.fault_project_id,
              kProjectIdCapacity);
  std::memcpy(target.unhealthy_project_id.data(), source.unhealthy_project_id,
              kProjectIdCapacity);
  target.consecutive_fault_count = source.consecutive_fault_count;
}

FixedRecordStatus mapStatus(amir_boot_wire_status_t status) noexcept {
  switch (status) {
    case AMIR_BOOT_WIRE_OK: return FixedRecordStatus::Valid;
    case AMIR_BOOT_WIRE_BAD_SIZE: return FixedRecordStatus::BadSize;
    case AMIR_BOOT_WIRE_BAD_MAGIC: return FixedRecordStatus::BadMagic;
    case AMIR_BOOT_WIRE_UNSUPPORTED_SCHEMA:
      return FixedRecordStatus::UnsupportedSchema;
    case AMIR_BOOT_WIRE_BAD_CRC: return FixedRecordStatus::BadCrc;
    case AMIR_BOOT_WIRE_BAD_ARGUMENT:
    case AMIR_BOOT_WIRE_INVALID_FIELD:
    default: return FixedRecordStatus::InvalidField;
  }
}

}  // namespace

bool sameFixedBootRecord(const FixedBootRecord& a,
                         const FixedBootRecord& b) noexcept {
  return a.sequence == b.sequence && a.phase == b.phase &&
         a.launch_slot == b.launch_slot &&
         a.preferred_project_id == b.preferred_project_id &&
         a.last_known_good_project_id == b.last_known_good_project_id &&
         a.launch_request_project_id == b.launch_request_project_id &&
         a.running_project_id == b.running_project_id &&
         a.fault_project_id == b.fault_project_id &&
         a.unhealthy_project_id == b.unhealthy_project_id &&
         a.consecutive_fault_count == b.consecutive_fault_count;
}

bool encodeFixedBootRecord(
    const FixedBootRecord& record,
    std::array<std::uint8_t, kBootRecordSize>& out) noexcept {
  amir_boot_record_wire_t wire{};
  toWire(record, wire);
  return amir_boot_record_wire_encode(&wire, out.data()) == AMIR_BOOT_WIRE_OK;
}

DecodedFixedBootRecord decodeFixedBootRecord(
    const std::uint8_t* bytes, std::size_t size) noexcept {
  DecodedFixedBootRecord result{};
  amir_boot_record_wire_t wire{};
  const auto status = amir_boot_record_wire_decode(bytes, size, &wire);
  result.status = mapStatus(status);
  if (status == AMIR_BOOT_WIRE_OK) fromWire(wire, result.record);
  return result;
}

FixedRecordChoice chooseFixedBootRecord(
    const DecodedFixedBootRecord& a,
    const DecodedFixedBootRecord& b) noexcept {
  const bool first_valid = a.status == FixedRecordStatus::Valid;
  const bool second_valid = b.status == FixedRecordStatus::Valid;
  if (first_valid && !second_valid) return FixedRecordChoice::First;
  if (!first_valid && second_valid) return FixedRecordChoice::Second;
  if (!first_valid && !second_valid) return FixedRecordChoice::None;

  const auto choice = amir_boot_record_choose_by_sequence(
      a.record.sequence, b.record.sequence, sameFixedBootRecord(a.record, b.record));
  switch (choice) {
    case AMIR_BOOT_RECORD_CHOICE_FIRST: return FixedRecordChoice::First;
    case AMIR_BOOT_RECORD_CHOICE_SECOND: return FixedRecordChoice::Second;
    case AMIR_BOOT_RECORD_CHOICE_NONE:
    default: return FixedRecordChoice::None;
  }
}

}  // namespace amir::boot_hub
