#pragma once

#include "repository_project_installer.hpp"
#include "mbedtls/md.h"

#include <string>

namespace amir::boot_hub {

// Verifies package bytes against the SHA-256 digest authenticated by the
// signed catalog. This is not a substitute for catalog signature validation.
class MbedTlsCatalogBoundImageVerifier final : public IImageVerifier {
 public:
  ~MbedTlsCatalogBoundImageVerifier() override;
  OperationResult verify(const PackageManifest& package,
                         const std::vector<std::uint8_t>& image) override;
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult begin(const PackageManifest& package) override;
  OperationResult update(const std::uint8_t* bytes, std::size_t size) override;
  OperationResult finish() override;
  void abort() noexcept override;
 private:
  mbedtls_md_context_t context_{};
  std::string expected_digest_;
  std::uint32_t expected_size_ = 0;
  std::uint32_t received_size_ = 0;
  bool initialized_ = false;
  bool active_ = false;
};

}  // namespace amir::boot_hub
