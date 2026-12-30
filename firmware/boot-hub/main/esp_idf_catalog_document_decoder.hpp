#pragma once

#include "catalog_refresh_coordinator.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace amir::boot_hub {

// Strict decoder for boot-hub/catalog.schema.json. The selected board controls
// which single release asset can be exposed through the current manifest API.
class EspIdfCatalogDocumentDecoder final : public ICatalogDocumentDecoder {
 public:
  explicit EspIdfCatalogDocumentDecoder(
      std::uint8_t target_board_mask) noexcept
      : target_board_mask_(target_board_mask) {}

  bool decode(const std::vector<std::uint8_t>& document,
              std::vector<CatalogProjectEntry>& entries,
              std::uint64_t& catalog_sequence) override;

 private:
  std::uint8_t target_board_mask_;
};

// Verifies a detached ASN.1 signature over the exact catalog bytes using
// SHA-256 and a caller-supplied PEM public key. Empty/unparseable keys fail
// closed. The private signing key must remain offline.
class MbedTlsCatalogSignatureVerifier final
    : public ICatalogSignatureVerifier {
 public:
  explicit MbedTlsCatalogSignatureVerifier(std::string_view public_key_pem);
  bool verify(const std::vector<std::uint8_t>& document,
              const std::vector<std::uint8_t>& signature,
              std::array<std::uint8_t, 32>& document_sha256) override;

 private:
  std::string public_key_pem_;
};

}  // namespace amir::boot_hub
