#pragma once

#include "boot_record_fixed.hpp"
#include "boot_record_storage.hpp"

#include <array>
#include <cstdint>

namespace amir::boot_hub {

enum class FixedStoreStatus : std::uint8_t {
  Ok,
  NoValidRecord,
  AlreadyInitialized,
  NotBlank,
  AmbiguousRecords,
  IoError,
  ReadbackMismatch,
  InvalidNextRecord
};

// Heap-free two-slot journal for boot-critical state. The storage adapter owns
// flash semantics; this class owns ordering, validation and readback policy.
class FixedBootControlStore {
 public:
  explicit FixedBootControlStore(IBootRecordStorage& storage) noexcept
      : storage_(storage) {}

  FixedStoreStatus load(FixedBootRecord& out,
                        std::uint8_t* active_slot = nullptr) noexcept;
  FixedStoreStatus initialize(const FixedBootRecord& initial) noexcept;
  FixedStoreStatus commit(const FixedBootRecord& next) noexcept;

 private:
  using RawSlots =
      std::array<std::array<std::uint8_t, kBootRecordSize>, 2>;
  using DecodedSlots = std::array<DecodedFixedBootRecord, 2>;

  FixedStoreStatus readBoth(DecodedSlots& decoded, RawSlots& raw) noexcept;

  IBootRecordStorage& storage_;
};

}  // namespace amir::boot_hub
