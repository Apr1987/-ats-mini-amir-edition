#pragma once

#include "catalog_refresh_coordinator.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace amir::boot_hub {

// ESP-IDF HTTPS transport. The document is fetched from the configured URL;
// its detached signature is fetched from the same URL with ".sig" appended.
// Network work runs on a dedicated bounded-stack task, never on the UI task.
// TLS server identity is checked with the ESP-IDF certificate bundle. The
// detached document signature is still verified separately by the coordinator.
class EspIdfCatalogDocumentTransport final : public ICatalogDocumentTransport {
 public:
  EspIdfCatalogDocumentTransport() = default;
  ~EspIdfCatalogDocumentTransport() override;

  OperationResult start(std::string_view https_url,
                        std::size_t maximum_document_bytes,
                        std::size_t maximum_signature_bytes) override;
  OperationResult poll(std::vector<std::uint8_t>& document,
                       std::vector<std::uint8_t>& signature,
                       bool& complete) override;
  void cancel() noexcept override;

 private:
  static void taskEntry(void* context);
  void run() noexcept;

  std::string url_;
  std::size_t maximum_document_bytes_ = 0;
  std::size_t maximum_signature_bytes_ = 0;
  std::vector<std::uint8_t> document_;
  std::vector<std::uint8_t> signature_;
  OperationResult result_{OperationCode::Busy, "HTTPS transfer is running."};
  std::atomic<bool> active_{false};
  std::atomic<bool> completed_{false};
  std::atomic<bool> cancelled_{false};
};

}  // namespace amir::boot_hub
