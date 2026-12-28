#include "boot_record.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

using namespace amir::boot_hub;

int main() {
  BootRecord source;
  source.sequence = 42;
  source.preferred_project_id = "amir-edition";
  source.last_known_good_project_id = "radio-stable";
  source.launch_request_project_id = "radio-next";
  source.running_project_id = "radio-next";
  source.consecutive_fault_count = 2;
  source.fault_project_id = "radio-next";
  source.unhealthy_project_id = "radio-old";

  const auto bytes = encodeBootRecord(source);
  const auto decoded = decodeBootRecord(bytes.data(), bytes.size());
  assert(decoded.status == RecordStatus::Valid);
  assert(decoded.record.sequence == source.sequence);
  assert(decoded.record.preferred_project_id == source.preferred_project_id);
  assert(decoded.record.last_known_good_project_id == source.last_known_good_project_id);
  assert(decoded.record.launch_request_project_id == source.launch_request_project_id);
  assert(decoded.record.running_project_id == source.running_project_id);
  assert(decoded.record.consecutive_fault_count == source.consecutive_fault_count);
  assert(decoded.record.fault_project_id == source.fault_project_id);
  assert(decoded.record.unhealthy_project_id == source.unhealthy_project_id);

  auto damaged = bytes;
  damaged[30] ^= 0x01;
  assert(decodeBootRecord(damaged.data(), damaged.size()).status == RecordStatus::BadCrc);
  assert(decodeBootRecord(bytes.data(), bytes.size() - 1).status == RecordStatus::BadSize);

  BootRecord newer = source;
  newer.sequence = 43;
  auto first = decodeBootRecord(bytes.data(), bytes.size());
  const auto newer_bytes = encodeBootRecord(newer);
  auto second = decodeBootRecord(newer_bytes.data(), newer_bytes.size());
  assert(chooseBootRecord(first, second) == RecordChoice::Second);

  BootRecord conflict = source;
  conflict.preferred_project_id = "different";
  const auto conflict_bytes = encodeBootRecord(conflict);
  assert(chooseBootRecord(first, decodeBootRecord(conflict_bytes.data(), conflict_bytes.size())) ==
         RecordChoice::None);

  BootRecord half = source;
  half.sequence = source.sequence + (std::uint64_t{1} << 63);
  const auto half_bytes = encodeBootRecord(half);
  assert(chooseBootRecord(first, decodeBootRecord(half_bytes.data(), half_bytes.size())) ==
         RecordChoice::None);

  std::cout << "BOOT HUB boot record codec tests passed\n";
}
