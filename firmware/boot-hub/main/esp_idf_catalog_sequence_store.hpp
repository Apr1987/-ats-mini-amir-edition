#pragma once
#include "catalog_sequence_store.hpp"
namespace amir::boot_hub {
class EspIdfCatalogSequenceStore final : public ICatalogSequenceStore {
 public:
  bool initialize() noexcept;
  bool ready() const noexcept { return ready_; }
  CatalogSequenceStoreStatus accept(const CatalogSequenceRecord& candidate) override;
 private:
  bool ready_ = false;
};
}  // namespace amir::boot_hub
