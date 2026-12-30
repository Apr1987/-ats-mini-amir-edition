#include "boot_record.hpp"

#include <algorithm>
#include <cstring>

namespace amir::boot_hub {
namespace {

bool copyId(const std::string& source,
            std::array<char, kProjectIdCapacity>& target) noexcept {
  if (source.size() >= target.size()) return false;
  target.fill('\0');
  if (!source.empty()) std::memcpy(target.data(), source.data(), source.size());
  return std::all_of(source.begin(), source.end(), [](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
  });
}

RecordStatus mapStatus(FixedRecordStatus status) noexcept {
  switch (status) {
    case FixedRecordStatus::Valid: return RecordStatus::Valid;
    case FixedRecordStatus::BadSize: return RecordStatus::BadSize;
    case FixedRecordStatus::BadMagic: return RecordStatus::BadMagic;
    case FixedRecordStatus::UnsupportedSchema:
      return RecordStatus::UnsupportedSchema;
    case FixedRecordStatus::BadCrc: return RecordStatus::BadCrc;
    case FixedRecordStatus::InvalidField:
    default: return RecordStatus::InvalidField;
  }
}

}  // namespace

bool toFixedBootRecord(const BootRecord& source,
                       FixedBootRecord& target) noexcept {
  target = FixedBootRecord{};
  target.sequence = source.sequence;
  target.phase = source.phase;
  target.launch_slot = source.launch_slot;
  target.consecutive_fault_count = source.consecutive_fault_count;
  return copyId(source.preferred_project_id, target.preferred_project_id) &&
         copyId(source.last_known_good_project_id,
                target.last_known_good_project_id) &&
         copyId(source.launch_request_project_id,
                target.launch_request_project_id) &&
         copyId(source.running_project_id, target.running_project_id) &&
         copyId(source.fault_project_id, target.fault_project_id) &&
         copyId(source.unhealthy_project_id, target.unhealthy_project_id);
}

BootRecord fromFixedBootRecord(const FixedBootRecord& source) {
  BootRecord target;
  target.sequence = source.sequence;
  target.phase = source.phase;
  target.launch_slot = source.launch_slot;
  target.consecutive_fault_count = source.consecutive_fault_count;
  target.preferred_project_id = source.preferred_project_id.data();
  target.last_known_good_project_id = source.last_known_good_project_id.data();
  target.launch_request_project_id = source.launch_request_project_id.data();
  target.running_project_id = source.running_project_id.data();
  target.fault_project_id = source.fault_project_id.data();
  target.unhealthy_project_id = source.unhealthy_project_id.data();
  return target;
}

bool encodeBootRecord(const BootRecord& record,
                      std::array<std::uint8_t, kBootRecordSize>& out) noexcept {
  FixedBootRecord fixed{};
  return toFixedBootRecord(record, fixed) && encodeFixedBootRecord(fixed, out);
}

DecodedBootRecord decodeBootRecord(const std::uint8_t* bytes, std::size_t size) {
  const auto fixed = decodeFixedBootRecord(bytes, size);
  DecodedBootRecord result;
  result.status = mapStatus(fixed.status);
  if (fixed.status == FixedRecordStatus::Valid)
    result.record = fromFixedBootRecord(fixed.record);
  return result;
}

RecordChoice chooseBootRecord(const DecodedBootRecord& a,
                              const DecodedBootRecord& b) {
  DecodedFixedBootRecord first;
  DecodedFixedBootRecord second;
  first.status = static_cast<FixedRecordStatus>(a.status);
  second.status = static_cast<FixedRecordStatus>(b.status);
  if (a.status == RecordStatus::Valid &&
      !toFixedBootRecord(a.record, first.record))
    first.status = FixedRecordStatus::InvalidField;
  if (b.status == RecordStatus::Valid &&
      !toFixedBootRecord(b.record, second.record))
    second.status = FixedRecordStatus::InvalidField;

  const auto choice = chooseFixedBootRecord(first, second);
  switch (choice) {
    case FixedRecordChoice::First: return RecordChoice::First;
    case FixedRecordChoice::Second: return RecordChoice::Second;
    case FixedRecordChoice::None:
    default: return RecordChoice::None;
  }
}

}  // namespace amir::boot_hub
