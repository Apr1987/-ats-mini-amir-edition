#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace amir::boot_hub {

constexpr std::size_t kBootRecordSize = 216;
constexpr std::size_t kProjectIdCapacity = 32;
constexpr std::uint16_t kBootRecordSchema = 1;

enum class StoreIoStatus : std::uint8_t { Ok, Error };

class IBootRecordStorage {
 public:
  virtual ~IBootRecordStorage() = default;
  virtual StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) = 0;
  virtual StoreIoStatus eraseSlot(std::uint8_t slot) = 0;
  virtual StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) = 0;
};

}  // namespace amir::boot_hub
