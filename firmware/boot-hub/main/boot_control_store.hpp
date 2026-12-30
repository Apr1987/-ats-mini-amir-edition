#pragma once

#include "boot_record.hpp"
#include "boot_record_storage.hpp"

#include <array>
#include <cstdint>

namespace amir::boot_hub {

enum class StoreStatus {
  Ok,
  NoValidRecord,
  AlreadyInitialized,
  NotBlank,
  AmbiguousRecords,
  IoError,
  ReadbackMismatch,
  InvalidNextRecord
};

class BootControlStore {
 public:
  explicit BootControlStore(IBootRecordStorage& storage) : storage_(storage) {}

  StoreStatus load(BootRecord& out, std::uint8_t* active_slot = nullptr);
  // Bootstrap only when both slots are completely erased.
  StoreStatus initialize(const BootRecord& initial);
  StoreStatus commit(const BootRecord& next);

 private:
  IBootRecordStorage& storage_;
  StoreStatus readBoth(
      std::array<DecodedBootRecord, 2>& decoded,
      std::array<std::array<std::uint8_t, kBootRecordSize>, 2>& raw);
};

}  // namespace amir::boot_hub
