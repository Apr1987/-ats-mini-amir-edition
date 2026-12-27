#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace amir::boot_hub {

constexpr std::size_t kBootRecordSize = 216;
constexpr std::size_t kProjectIdCapacity = 32;
constexpr std::uint16_t kBootRecordSchema = 1;

struct BootRecord {
  std::uint64_t sequence = 0;
  std::string preferred_project_id;
  std::string last_known_good_project_id;
  std::string launch_request_project_id;
  std::string running_project_id;
  std::uint32_t consecutive_fault_count = 0;
  std::string fault_project_id;
  std::string unhealthy_project_id;
};

enum class RecordStatus { Valid, BadSize, BadMagic, UnsupportedSchema, BadCrc, InvalidField };
enum class RecordChoice { First, Second, None };

struct DecodedBootRecord {
  RecordStatus status = RecordStatus::BadSize;
  BootRecord record;
};

// Returns false for an invalid project ID; no exceptions or heap allocation.
bool encodeBootRecord(const BootRecord& record,
                      std::array<std::uint8_t, kBootRecordSize>& out) noexcept;
DecodedBootRecord decodeBootRecord(const std::uint8_t* bytes, std::size_t size);
RecordChoice chooseBootRecord(const DecodedBootRecord& first,
                              const DecodedBootRecord& second);

}  // namespace amir::boot_hub
