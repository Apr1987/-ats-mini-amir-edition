#include "boot_record.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

using namespace amir::boot_hub;

int main() {
  BootRecord source;
  source.sequence = 42;
  source.phase = BootPhase::Requested;
  source.launch_slot = kBootLaunchSlotPrimary;
  source.preferred_project_id = "amir-edition";
  source.last_known_good_project_id = "radio-stable";
  source.launch_request_project_id = "radio-next";
  source.consecutive_fault_count = 2;
  source.fault_project_id = "radio-next";
  source.unhealthy_project_id = "radio-old";

  std::array<std::uint8_t, kBootRecordSize> bytes{};
  assert(encodeBootRecord(source, bytes));
  const auto decoded = decodeBootRecord(bytes.data(), bytes.size());
  assert(decoded.status == RecordStatus::Valid);
  assert(decoded.record.sequence == source.sequence);
  assert(decoded.record.phase == source.phase);
  assert(decoded.record.launch_slot == source.launch_slot);
  assert(decoded.record.preferred_project_id == source.preferred_project_id);
  assert(decoded.record.last_known_good_project_id == source.last_known_good_project_id);
  assert(decoded.record.launch_request_project_id == source.launch_request_project_id);
  assert(decoded.record.running_project_id.empty());
  assert(decoded.record.consecutive_fault_count == source.consecutive_fault_count);
  assert(decoded.record.fault_project_id == source.fault_project_id);
  assert(decoded.record.unhealthy_project_id == source.unhealthy_project_id);

  auto damaged = bytes;
  damaged[30] ^= 0x01;
  assert(decodeBootRecord(damaged.data(), damaged.size()).status == RecordStatus::BadCrc);
  assert(decodeBootRecord(bytes.data(), bytes.size() - 1).status == RecordStatus::BadSize);

  BootRecord newer = source;
  newer.sequence = 43;
  std::array<std::uint8_t, kBootRecordSize> newer_bytes{};
  assert(encodeBootRecord(newer, newer_bytes));
  auto first = decodeBootRecord(bytes.data(), bytes.size());
  auto second = decodeBootRecord(newer_bytes.data(), newer_bytes.size());
  assert(chooseBootRecord(first, second) == RecordChoice::Second);

  BootRecord conflict = source;
  conflict.preferred_project_id = "different";
  std::array<std::uint8_t, kBootRecordSize> conflict_bytes{};
  assert(encodeBootRecord(conflict, conflict_bytes));
  assert(chooseBootRecord(first, decodeBootRecord(conflict_bytes.data(), conflict_bytes.size())) ==
         RecordChoice::None);

  BootRecord half = source;
  half.sequence = source.sequence + (std::uint64_t{1} << 63);
  std::array<std::uint8_t, kBootRecordSize> half_bytes{};
  assert(encodeBootRecord(half, half_bytes));
  assert(chooseBootRecord(first, decodeBootRecord(half_bytes.data(), half_bytes.size())) ==
         RecordChoice::None);

  BootRecord invalid = source;
  invalid.preferred_project_id = "this-project-id-is-far-too-long-to-fit";
  std::array<std::uint8_t, kBootRecordSize> invalid_bytes{};
  assert(!encodeBootRecord(invalid, invalid_bytes));

  BootRecord idle;
  std::array<std::uint8_t, kBootRecordSize> idle_bytes{};
  assert(encodeBootRecord(idle, idle_bytes));
  assert(decodeBootRecord(idle_bytes.data(), idle_bytes.size()).status ==
         RecordStatus::Valid);

  std::cout << "BOOT HUB boot record codec tests passed\n";
}
