#pragma once

#include "boot_record_wire.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace amir::boot_hub {

constexpr std::size_t kBootRecordSize = AMIR_BOOT_RECORD_WIRE_SIZE;
constexpr std::size_t kProjectIdCapacity = AMIR_BOOT_PROJECT_ID_CAPACITY;
constexpr std::uint16_t kBootRecordSchema = AMIR_BOOT_RECORD_WIRE_SCHEMA;
constexpr std::uint8_t kBootLaunchSlotEmpty = AMIR_BOOT_RECORD_WIRE_EMPTY_SLOT;
constexpr std::uint8_t kBootLaunchSlotPrimary = 0u;

enum class BootPhase : std::uint8_t {
  Idle = AMIR_BOOT_PHASE_IDLE,
  Requested = AMIR_BOOT_PHASE_REQUESTED,
  Running = AMIR_BOOT_PHASE_RUNNING,
  ReturnManager = AMIR_BOOT_PHASE_RETURN_MANAGER
};

enum class StoreIoStatus : std::uint8_t { Ok, Error };

class IBootRecordStorage {
 public:
  virtual ~IBootRecordStorage() = default;
  virtual StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) = 0;
  virtual StoreIoStatus eraseSlot(std::uint8_t slot) = 0;
  // Must inspect the complete physical erase unit owned by this logical slot,
  // not merely the encoded record bytes.
  virtual StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) = 0;
  virtual StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) = 0;
};

}  // namespace amir::boot_hub
