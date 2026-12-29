#include "catalog_refresh_coordinator.hpp"

#include <utility>

namespace amir::boot_hub {

CatalogRefreshCoordinator::CatalogRefreshCoordinator(
    CatalogRepository& repository, ICatalogDocumentTransport& transport,
    ICatalogSignatureVerifier& verifier,
    ICatalogDocumentDecoder& decoder,
    ICatalogSequenceStore& sequence_store) noexcept
    : repository_(repository),
      transport_(transport),
      verifier_(verifier),
      decoder_(decoder),
      sequence_store_(sequence_store) {}

OperationResult CatalogRefreshCoordinator::start(std::string_view https_url) {
  if (state_ == CatalogRefreshState::InProgress)
    return {OperationCode::Busy, "Catalog refresh is already running."};
  if (!CatalogRepository::validHttpsUrl(https_url))
    return fail(OperationCode::InvalidPackage,
                "Catalog endpoint must be a valid HTTPS URL.");

  document_.clear();
  signature_.clear();
  const auto result = transport_.start(
      https_url, kMaximumDocumentBytes, kMaximumSignatureBytes);
  if (!result.ok()) {
    // A transport may have allocated a session or partially opened a socket
    // before reporting failure. Cancellation is idempotent by contract.
    transport_.cancel();
    return fail(result.code, "Unable to start catalog transport.");
  }
  state_ = CatalogRefreshState::InProgress;
  return {OperationCode::Busy, "Catalog refresh started."};
}

OperationResult CatalogRefreshCoordinator::poll() {
  if (state_ != CatalogRefreshState::InProgress)
    return {OperationCode::Unsupported, "No catalog refresh is running."};

  bool complete = false;
  const auto transfer = transport_.poll(document_, signature_, complete);
  if (transfer.code == OperationCode::Busy || (!complete && transfer.ok()))
    return {OperationCode::Busy, "Catalog download is still in progress."};
  if (!transfer.ok())
    return fail(transfer.code, "Catalog transport failed.");

  if (document_.empty() || document_.size() > kMaximumDocumentBytes ||
      signature_.empty() || signature_.size() > kMaximumSignatureBytes)
    return fail(OperationCode::InvalidPackage,
                "Catalog document or signature exceeds its allowed bounds.");

  std::array<std::uint8_t, 32> digest{};
  if (!verifier_.verify(document_, signature_, digest))
    return fail(OperationCode::VerificationFailed, "Catalog signature verification failed.");
  std::vector<CatalogProjectEntry> entries;
  std::uint64_t sequence = 0U;
  if (!decoder_.decode(document_, entries, sequence) || sequence == 0U)
    return fail(OperationCode::InvalidPackage, "Signed catalog or sequence is invalid.");
  if (!CatalogRepository::validateDocument(entries))
    return fail(OperationCode::InvalidPackage, "Signed catalog document is invalid.");
  const auto stored = sequence_store_.accept(CatalogSequenceRecord{sequence, digest});
  if (stored == CatalogSequenceStoreStatus::RollbackRejected ||
      stored == CatalogSequenceStoreStatus::EquivocationRejected)
    return fail(OperationCode::VerificationFailed, "Catalog replay or equivocation rejected.");
  if (stored != CatalogSequenceStoreStatus::Accepted &&
      stored != CatalogSequenceStoreStatus::AlreadyAccepted)
    return fail(OperationCode::StorageUnavailable, "Catalog anti-rollback state unavailable or corrupt.");
  // Persist the authenticated sequence before publishing the catalog. An
  // identical retry after interruption is accepted idempotently by the store.
  if (!repository_.replaceDocument(std::move(entries)))
    return fail(OperationCode::InvalidPackage, "Catalog repository commit failed.");
  state_ = CatalogRefreshState::Ready;
  document_.clear();
  signature_.clear();
  return {OperationCode::Ok, "Signed catalog committed successfully."};
}

void CatalogRefreshCoordinator::cancel() noexcept {
  if (state_ != CatalogRefreshState::InProgress) return;
  transport_.cancel();
  document_.clear();
  signature_.clear();
  state_ = CatalogRefreshState::Cancelled;
}

OperationResult CatalogRefreshCoordinator::fail(OperationCode code,
                                                 const char* message) {
  if (state_ == CatalogRefreshState::InProgress) transport_.cancel();
  document_.clear();
  signature_.clear();
  state_ = CatalogRefreshState::Failed;
  return {code, message};
}

}  // namespace amir::boot_hub
