#pragma once

#include "boot_record_storage.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace amir::boot_hub {

// Heap-free logical representation. The shared C codec owns the wire format.
struct FixedBootRecord {
  std::uint64_t sequence = 0;
  BootPhase phase = BootPhase::Idle;
  std::uint8_t launch_slot = kBootLaunchSlotEmpty;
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

bool encodeFixedBootRecord(
    const FixedBootRecord& record,
    std::array<std::uint8_t, kBootRecordSize>& out) noexcept;
DecodedFixedBootRecord decodeFixedBootRecord(
    const std::uint8_t* bytes, std::size_t size) noexcept;
bool sameFixedBootRecord(const FixedBootRecord& a,
                         const FixedBootRecord& b) noexcept;
FixedRecordChoice chooseFixedBootRecord(
    const DecodedFixedBootRecord& first,
    const DecodedFixedBootRecord& second) noexcept;

}  // namespace amir::boot_hub
