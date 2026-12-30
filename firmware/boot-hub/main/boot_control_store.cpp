#include "boot_control_store.hpp"

#include "fixed_boot_control_store.hpp"

namespace amir::boot_hub {
namespace {

StoreStatus mapStatus(FixedStoreStatus status) noexcept {
  switch (status) {
    case FixedStoreStatus::Ok: return StoreStatus::Ok;
    case FixedStoreStatus::NoValidRecord: return StoreStatus::NoValidRecord;
    case FixedStoreStatus::AlreadyInitialized:
      return StoreStatus::AlreadyInitialized;
    case FixedStoreStatus::NotBlank: return StoreStatus::NotBlank;
    case FixedStoreStatus::AmbiguousRecords:
      return StoreStatus::AmbiguousRecords;
    case FixedStoreStatus::IoError: return StoreStatus::IoError;
    case FixedStoreStatus::ReadbackMismatch:
      return StoreStatus::ReadbackMismatch;
    case FixedStoreStatus::InvalidNextRecord:
    default: return StoreStatus::InvalidNextRecord;
  }
}

}  // namespace

StoreStatus BootControlStore::load(BootRecord& out,
                                   std::uint8_t* active_slot) {
  FixedBootControlStore fixed_store(storage_);
  FixedBootRecord fixed{};
  const auto status = fixed_store.load(fixed, active_slot);
  if (status == FixedStoreStatus::Ok) out = fromFixedBootRecord(fixed);
  return mapStatus(status);
}

StoreStatus BootControlStore::initialize(const BootRecord& initial) {
  FixedBootRecord fixed{};
  if (!toFixedBootRecord(initial, fixed))
    return StoreStatus::InvalidNextRecord;
  FixedBootControlStore fixed_store(storage_);
  return mapStatus(fixed_store.initialize(fixed));
}

StoreStatus BootControlStore::commit(const BootRecord& next) {
  FixedBootRecord fixed{};
  if (!toFixedBootRecord(next, fixed))
    return StoreStatus::InvalidNextRecord;
  FixedBootControlStore fixed_store(storage_);
  return mapStatus(fixed_store.commit(fixed));
}

}  // namespace amir::boot_hub
