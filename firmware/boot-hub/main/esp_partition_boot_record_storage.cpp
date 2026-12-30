#include "esp_partition_boot_record_storage.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace amir::boot_hub {
namespace {

constexpr std::size_t kEraseSectorSize = 4096;
constexpr std::size_t kJournalSlotCount = 2;
constexpr std::size_t kJournalPartitionSize =
    kEraseSectorSize * kJournalSlotCount;
constexpr std::uint8_t kBootControlPartitionSubtype = 0x41;
constexpr char kBootControlPartitionLabel[] = "bootctl";
constexpr std::size_t kReadChunkSize = 128;

}  // namespace

EspPartitionBootRecordStorage::EspPartitionBootRecordStorage(
    const esp_partition_t* partition) noexcept
    : partition_(partition), valid_(false) {
  if (partition_ == nullptr) return;

  // Refuse to operate on a generic data partition. This prevents accidental
  // reuse of NVS, LittleFS, OTA metadata, or the project image pool.
  valid_ = partition_->type == ESP_PARTITION_TYPE_DATA &&
           partition_->subtype == kBootControlPartitionSubtype &&
           partition_->address % kEraseSectorSize == 0 &&
           partition_->size == kJournalPartitionSize &&
           std::strcmp(partition_->label, kBootControlPartitionLabel) == 0;
}

bool EspPartitionBootRecordStorage::slotOffset(
    std::uint8_t slot, std::size_t& offset) const noexcept {
  if (!valid_ || slot >= kJournalSlotCount) return false;
  offset = static_cast<std::size_t>(slot) * kEraseSectorSize;
  return true;
}

StoreIoStatus EspPartitionBootRecordStorage::readSlot(
    std::uint8_t slot,
    std::array<std::uint8_t, kBootRecordSize>& out) {
  std::size_t offset = 0;
  if (!slotOffset(slot, offset)) return StoreIoStatus::Error;
  return esp_partition_read(partition_, offset, out.data(), out.size()) ==
                 ESP_OK
             ? StoreIoStatus::Ok
             : StoreIoStatus::Error;
}

StoreIoStatus EspPartitionBootRecordStorage::eraseSlot(std::uint8_t slot) {
  std::size_t offset = 0;
  if (!slotOffset(slot, offset)) return StoreIoStatus::Error;
  return esp_partition_erase_range(partition_, offset, kEraseSectorSize) ==
                 ESP_OK
             ? StoreIoStatus::Ok
             : StoreIoStatus::Error;
}

StoreIoStatus EspPartitionBootRecordStorage::isSlotErased(
    std::uint8_t slot, bool& out) {
  std::size_t offset = 0;
  if (!slotOffset(slot, offset)) return StoreIoStatus::Error;

  // Inspect the entire physical erase sector, but keep stack use bounded.
  std::array<std::uint8_t, kReadChunkSize> chunk{};
  out = true;
  for (std::size_t position = 0; position < kEraseSectorSize;
       position += chunk.size()) {
    if (esp_partition_read(partition_, offset + position, chunk.data(),
                           chunk.size()) != ESP_OK) {
      return StoreIoStatus::Error;
    }
    if (!std::all_of(chunk.begin(), chunk.end(),
                     [](std::uint8_t value) { return value == 0xFF; })) {
      out = false;
      return StoreIoStatus::Ok;
    }
  }
  return StoreIoStatus::Ok;
}

StoreIoStatus EspPartitionBootRecordStorage::writeSlot(
    std::uint8_t slot,
    const std::array<std::uint8_t, kBootRecordSize>& data) {
  std::size_t offset = 0;
  if (!slotOffset(slot, offset)) return StoreIoStatus::Error;
  if (esp_partition_write(partition_, offset, data.data(), data.size()) !=
      ESP_OK) {
    return StoreIoStatus::Error;
  }

  // A journal commit is only acknowledged after the physical bytes are read
  // back and match. The record is small, so this bounded stack buffer avoids
  // heap allocation and catches silent/partial flash-write failures.
  std::array<std::uint8_t, kBootRecordSize> readback{};
  if (esp_partition_read(partition_, offset, readback.data(), readback.size()) !=
          ESP_OK ||
      readback != data) {
    return StoreIoStatus::Error;
  }
  return StoreIoStatus::Ok;
}

}  // namespace amir::boot_hub
