#pragma once

#include "repository_project_installer.hpp"

namespace amir::boot_hub {

// Bounded HTTPS package transport. It delivers at most 6 MiB in chunks no
// larger than 1024 bytes and relies on ESP-IDF's certificate bundle for TLS
// peer authentication. The signed catalog supplies the expected SHA-256.
class EspIdfHttpsPackageSource final : public IPackageSource {
 public:
  OperationResult fetch(std::string_view uri,
                        std::vector<std::uint8_t>& output) override;
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult fetchChunks(std::string_view uri,
                              IPackageChunkSink& sink) override;
};

}  // namespace amir::boot_hub
