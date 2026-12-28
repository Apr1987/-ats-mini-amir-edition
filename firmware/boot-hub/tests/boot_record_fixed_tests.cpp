#include "boot_record_fixed.hpp"
#include "boot_record.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <type_traits>

using namespace amir::boot_hub;

namespace {
void setId(std::array<char, kProjectIdCapacity>& out, const char* value) {
  out.fill('\0');
  const auto n = std::strlen(value);
  assert(n < out.size());
  std::memcpy(out.data(), value, n);
}
}  // namespace

int main() {
  static_assert(std::is_trivially_copyable<FixedBootRecord>::value,
                "fixed record must be trivially copyable");
  static_assert(sizeof(FixedBootRecord) <= 216,
                "fixed logical record should remain compact");

  FixedBootRecord fixed{};
  fixed.sequence = 42;
  fixed.phase = BootPhase::Requested;
  fixed.launch_slot = kBootLaunchSlotPrimary;
  setId(fixed.preferred_project_id, "amir-edition");
  setId(fixed.last_known_good_project_id, "radio-stable");
  setId(fixed.launch_request_project_id, "radio-next");
  fixed.consecutive_fault_count = 2;
  setId(fixed.fault_project_id, "radio-next");
  setId(fixed.unhealthy_project_id, "radio-old");

  std::array<std::uint8_t, kBootRecordSize> fixedBytes{};
  assert(encodeFixedBootRecord(fixed, fixedBytes));
  const auto decoded = decodeFixedBootRecord(fixedBytes.data(), fixedBytes.size());
  assert(decoded.status == FixedRecordStatus::Valid);
  assert(decoded.record.sequence == fixed.sequence);
  assert(decoded.record.phase == fixed.phase);
  assert(decoded.record.launch_slot == fixed.launch_slot);
  assert(decoded.record.preferred_project_id == fixed.preferred_project_id);
  assert(decoded.record.last_known_good_project_id == fixed.last_known_good_project_id);
  assert(decoded.record.launch_request_project_id == fixed.launch_request_project_id);
  assert(std::all_of(decoded.record.running_project_id.begin(),
                     decoded.record.running_project_id.end(),
                     [](char value) { return value == '\0'; }));
  assert(decoded.record.consecutive_fault_count == fixed.consecutive_fault_count);
  assert(decoded.record.fault_project_id == fixed.fault_project_id);
  assert(decoded.record.unhealthy_project_id == fixed.unhealthy_project_id);

  BootRecord dynamic;
  dynamic.sequence = fixed.sequence;
  dynamic.phase = fixed.phase;
  dynamic.launch_slot = fixed.launch_slot;
  dynamic.preferred_project_id = "amir-edition";
  dynamic.last_known_good_project_id = "radio-stable";
  dynamic.launch_request_project_id = "radio-next";
  dynamic.consecutive_fault_count = 2;
  dynamic.fault_project_id = "radio-next";
  dynamic.unhealthy_project_id = "radio-old";
  std::array<std::uint8_t, kBootRecordSize> dynamicBytes{};
  assert(encodeBootRecord(dynamic, dynamicBytes));
  assert(fixedBytes == dynamicBytes);

  auto damaged = fixedBytes;
  damaged[30] ^= 0x01;
  assert(decodeFixedBootRecord(damaged.data(), damaged.size()).status ==
         FixedRecordStatus::BadCrc);
  assert(decodeFixedBootRecord(fixedBytes.data(), fixedBytes.size() - 1).status ==
         FixedRecordStatus::BadSize);
  assert(decodeFixedBootRecord(nullptr, fixedBytes.size()).status ==
         FixedRecordStatus::InvalidField);

  FixedBootRecord newer = fixed;
  newer.sequence = 43;
  std::array<std::uint8_t, kBootRecordSize> newerBytes{};
  assert(encodeFixedBootRecord(newer, newerBytes));
  assert(chooseFixedBootRecord(decoded,
         decodeFixedBootRecord(newerBytes.data(), newerBytes.size())) ==
         FixedRecordChoice::Second);

  FixedBootRecord conflict = fixed;
  setId(conflict.preferred_project_id, "different");
  std::array<std::uint8_t, kBootRecordSize> conflictBytes{};
  assert(encodeFixedBootRecord(conflict, conflictBytes));
  assert(chooseFixedBootRecord(decoded,
         decodeFixedBootRecord(conflictBytes.data(), conflictBytes.size())) ==
         FixedRecordChoice::None);

  FixedBootRecord invalid = fixed;
  invalid.preferred_project_id.fill('x');
  assert(!encodeFixedBootRecord(invalid, damaged));

  FixedBootRecord maxId{};
  setId(maxId.preferred_project_id, "1234567890123456789012345678901");
  assert(encodeFixedBootRecord(maxId, damaged));
  maxId.preferred_project_id[31] = 'x';
  assert(!encodeFixedBootRecord(maxId, damaged));

  std::cout << "BOOT HUB fixed boot record tests passed\n";
}
