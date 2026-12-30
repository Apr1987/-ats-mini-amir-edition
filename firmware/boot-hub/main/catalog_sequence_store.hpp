#pragma once
#include <array>
#include <cstdint>
namespace amir::boot_hub {
struct CatalogSequenceRecord {
  std::uint64_t sequence = 0;
  std::array<std::uint8_t, 32> document_sha256{};
};
enum class CatalogSequenceStoreStatus : std::uint8_t {
  Accepted, AlreadyAccepted, RollbackRejected, EquivocationRejected,
  CorruptState, Unavailable
};
class ICatalogSequenceStore {
 public:
  virtual ~ICatalogSequenceStore() = default;
  virtual CatalogSequenceStoreStatus accept(const CatalogSequenceRecord& candidate) = 0;
};
}  // namespace amir::boot_hub
