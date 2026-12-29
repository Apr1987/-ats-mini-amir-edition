#pragma once

#include "catalog_repository.hpp"
#include "catalog_sequence_store.hpp"
#include "project_services.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace amir::boot_hub {

// Transport implementations must perform bounded, asynchronous I/O. poll()
// may return Busy while data is arriving; it must never block waiting for I/O.
class ICatalogDocumentTransport {
 public:
  virtual ~ICatalogDocumentTransport() = default;
  virtual OperationResult start(std::string_view https_url,
                                std::size_t maximum_document_bytes,
                                std::size_t maximum_signature_bytes) = 0;
  virtual OperationResult poll(std::vector<std::uint8_t>& document,
                               std::vector<std::uint8_t>& signature,
                               bool& complete) = 0;
  virtual void cancel() noexcept = 0;
};

// Verifies the exact document bytes, not a parsed/re-serialized JSON object.
// Implementations must pin a real trust root; test verifiers are host-only.
class ICatalogSignatureVerifier {
 public:
  virtual ~ICatalogSignatureVerifier() = default;
  virtual bool verify(const std::vector<std::uint8_t>& document,
                      const std::vector<std::uint8_t>& signature,
                      std::array<std::uint8_t, 32>& document_sha256) = 0;
};

class ICatalogDocumentDecoder {
 public:
  virtual ~ICatalogDocumentDecoder() = default;
  virtual bool decode(const std::vector<std::uint8_t>& document,
                      std::vector<CatalogProjectEntry>& entries,
                      std::uint64_t& catalog_sequence) = 0;
};

enum class CatalogRefreshState : std::uint8_t {
  Idle, InProgress, Ready, Failed, Cancelled
};

// Non-blocking orchestration boundary for signed catalog refresh. It commits
// only after bounded transport completion, signature verification, decoding,
// and whole-document repository validation have all succeeded.
class CatalogRefreshCoordinator final {
 public:
  static constexpr std::size_t kMaximumDocumentBytes = 256U * 1024U;
  static constexpr std::size_t kMaximumSignatureBytes = 512U;

  CatalogRefreshCoordinator(CatalogRepository& repository,
                            ICatalogDocumentTransport& transport,
                            ICatalogSignatureVerifier& verifier,
                            ICatalogDocumentDecoder& decoder,
                            ICatalogSequenceStore& sequence_store) noexcept;

  OperationResult start(std::string_view https_url);
  OperationResult poll();
  void cancel() noexcept;

  CatalogRefreshState state() const noexcept { return state_; }

 private:
  OperationResult fail(OperationCode code, const char* message);
  CatalogRepository& repository_;
  ICatalogDocumentTransport& transport_;
  ICatalogSignatureVerifier& verifier_;
  ICatalogDocumentDecoder& decoder_;
  ICatalogSequenceStore& sequence_store_;
  CatalogRefreshState state_ = CatalogRefreshState::Idle;
  std::vector<std::uint8_t> document_;
  std::vector<std::uint8_t> signature_;
};

}  // namespace amir::boot_hub
