#pragma once

#include "boot_record_storage.hpp"
#include "esp_partition.h"

namespace amir::boot_hub {

// ESP-IDF adapter for the dedicated two-sector BOOT HUB journal partition.
// The caller supplies the partition explicitly; this class never discovers,
// formats, or selects a partition on its own.
class EspPartitionBootRecordStorage final : public IBootRecordStorage {
 public:
  explicit EspPartitionBootRecordStorage(
      const esp_partition_t* partition) noexcept;

  bool ready() const noexcept { return valid_; }

  StoreIoStatus readSlot(
      std::uint8_t slot,
      std::array<std::uint8_t, kBootRecordSize>& out) override;
  StoreIoStatus eraseSlot(std::uint8_t slot) override;
  StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) override;
  StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) override;

 private:
  bool slotOffset(std::uint8_t slot, std::size_t& offset) const noexcept;

  const esp_partition_t* partition_;
  bool valid_;
};

}  // namespace amir::boot_hub
