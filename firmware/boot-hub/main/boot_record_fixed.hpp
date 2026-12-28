#pragma once

#include "boot_record_storage.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace amir::boot_hub {

// Heap-free representation for boot-critical code. This is a logical structure,
// not a packed on-flash struct; serialization remains explicitly little-endian.
struct FixedBootRecord {
  std::uint64_t sequence = 0;
  std::array<char, kProjectIdCapacity> preferred_project_id{};
  std::array<char, kProjectIdCapacity> last_known_good_project_id{};
  std::array<char, kProjectIdCapacity> launch_request_project_id{};
  std::array<char, kProjectIdCapacity> running_project_id{};
  std::uint32_t consecutive_fault_count = 0;
  std::array<char, kProjectIdCapacity> fault_project_id{};
  std::array<char, kProjectIdCapacity> unhealthy_project_id{};
};

enum class FixedRecordStatus : std::uint8_t {
  Valid,
  BadSize,
  BadMagic,
  UnsupportedSchema,
  BadCrc,
  InvalidField
};

enum class FixedRecordChoice : std::uint8_t { First, Second, None };

struct DecodedFixedBootRecord {
  FixedRecordStatus status = FixedRecordStatus::BadSize;
  FixedBootRecord record{};
};

// These functions use only caller-owned fixed-size buffers. They do not allocate.
bool encodeFixedBootRecord(
    const FixedBootRecord& record,
    std::array<std::uint8_t, kBootRecordSize>& out) noexcept;
DecodedFixedBootRecord decodeFixedBootRecord(
    const std::uint8_t* bytes, std::size_t size) noexcept;
FixedRecordChoice chooseFixedBootRecord(
    const DecodedFixedBootRecord& first,
    const DecodedFixedBootRecord& second) noexcept;

}  // namespace amir::boot_hub
