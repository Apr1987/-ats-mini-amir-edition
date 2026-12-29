#pragma once

#include "repository_project_installer.hpp"

namespace amir::boot_hub {

// Verifies package bytes against the SHA-256 digest authenticated by the
// signed catalog. This is not a substitute for catalog signature validation.
class MbedTlsCatalogBoundImageVerifier final : public IImageVerifier {
 public:
  OperationResult verify(const PackageManifest& package,
                         const std::vector<std::uint8_t>& image) override;
};

}  // namespace amir::boot_hub
