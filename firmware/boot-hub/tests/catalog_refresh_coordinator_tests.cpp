#include "catalog_refresh_coordinator.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

using namespace amir::boot_hub;

namespace {
class FakeTransport final : public ICatalogDocumentTransport {
 public:
  OperationResult start(std::string_view url, std::size_t max_document,
                        std::size_t max_signature) override {
    ++starts;
    last_url = std::string(url);
    document_limit = max_document;
    signature_limit = max_signature;
    return start_result;
  }
  OperationResult poll(std::vector<std::uint8_t>& out_document,
                       std::vector<std::uint8_t>& out_signature,
                       bool& complete) override {
    ++polls;
    if (pending_polls != 0) {
      --pending_polls;
      complete = false;
      return {OperationCode::Busy, "pending"};
    }
    out_document = document;
    out_signature = signature;
    complete = transfer_complete;
    return poll_result;
  }
  void cancel() noexcept override { ++cancels; }
  unsigned starts = 0, polls = 0, cancels = 0, pending_polls = 0;
  std::size_t document_limit = 0, signature_limit = 0;
  std::string last_url;
  std::vector<std::uint8_t> document{'{', '}'};
  std::vector<std::uint8_t> signature{1, 2, 3};
  bool transfer_complete = true;
  OperationResult start_result{OperationCode::Ok, {}};
  OperationResult poll_result{OperationCode::Ok, {}};
};

class FakeVerifier final : public ICatalogSignatureVerifier {
 public:
  bool verify(const std::vector<std::uint8_t>& document,
              const std::vector<std::uint8_t>& signature) override {
    ++calls;
    seen_document = document;
    return accepted && !document.empty() && signature == expected_signature;
  }
  unsigned calls = 0;
  bool accepted = true;
  std::vector<std::uint8_t> expected_signature{1, 2, 3};
  std::vector<std::uint8_t> seen_document;
};

class FakeDecoder final : public ICatalogDocumentDecoder {
 public:
  bool decode(const std::vector<std::uint8_t>& document,
              std::vector<CatalogProjectEntry>& entries) override {
    ++calls;
    if (!accepted || document.empty()) return false;
    CatalogProjectEntry entry;
    entry.summary.id = "signed-radio";
    entry.summary.name = "Signed Radio";
    entry.summary.version = "1.0";
    entry.summary.image_size = 4096;
    entry.summary.board_mask = CatalogBoardOspi;
    entry.summary.installable = true;
    entry.details.maintainer = "Trusted Publisher";
    entry.details.repository_url = "https://example.invalid/repository";
    entry.details.release_url = "https://example.invalid/release.bin";
    entry.details.image_sha256 = std::string(64, 'a');
    entries.push_back(std::move(entry));
    return true;
  }
  unsigned calls = 0;
  bool accepted = true;
};

struct Fixture {
  CatalogRepository repository;
  FakeTransport transport;
  FakeVerifier verifier;
  FakeDecoder decoder;
  CatalogRefreshCoordinator coordinator{
      repository, transport, verifier, decoder};

  Fixture() {
    CatalogProjectSummary old;
    old.id = "old-radio";
    old.name = "Old Radio";
    old.version = "0.9";
    repository.replace({old});
  }
};

void testSuccessfulNonBlockingCommit() {
  Fixture f;
  f.transport.pending_polls = 2;
  assert(f.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(f.transport.document_limit ==
         CatalogRefreshCoordinator::kMaximumDocumentBytes);
  assert(f.transport.signature_limit ==
         CatalogRefreshCoordinator::kMaximumSignatureBytes);
  assert(f.coordinator.poll().code == OperationCode::Busy);
  assert(f.coordinator.poll().code == OperationCode::Busy);
  const auto result = f.coordinator.poll();
  assert(result.ok());
  assert(f.coordinator.state() == CatalogRefreshState::Ready);
  assert(f.repository.size() == 1);
  assert(f.repository.find("signed-radio") != nullptr);
  assert(f.repository.find("old-radio") == nullptr);
  assert(f.verifier.calls == 1 && f.decoder.calls == 1);
  assert(f.verifier.seen_document == f.transport.document);
}

void testInvalidEndpointRejectedBeforeNetwork() {
  Fixture f;
  const auto result = f.coordinator.start("http://catalog.example.invalid/index.json");
  assert(result.code == OperationCode::InvalidPackage);
  assert(f.transport.starts == 0);
  assert(f.coordinator.state() == CatalogRefreshState::Failed);
  assert(f.repository.find("old-radio") != nullptr);
}

void testConcurrentStartRejected() {
  Fixture f;
  f.transport.pending_polls = 2;
  assert(f.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(f.coordinator.start("https://catalog.example.invalid/other.json").code ==
         OperationCode::Busy);
  assert(f.transport.starts == 1);
}

void testSignatureFailurePreservesPreviousCatalog() {
  Fixture f;
  f.verifier.accepted = false;
  assert(f.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(f.coordinator.poll().code == OperationCode::VerificationFailed);
  assert(f.coordinator.state() == CatalogRefreshState::Failed);
  assert(f.repository.find("old-radio") != nullptr);
  assert(f.repository.find("signed-radio") == nullptr);
  assert(f.decoder.calls == 0);
}

void testDecoderFailurePreservesPreviousCatalog() {
  Fixture f;
  f.decoder.accepted = false;
  assert(f.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(f.coordinator.poll().code == OperationCode::InvalidPackage);
  assert(f.repository.find("old-radio") != nullptr);
}

void testInvalidDecodedDocumentPreservesPreviousCatalog() {
  Fixture f;
  f.decoder.accepted = true;
  // A decoder that emits a syntactically decoded but invalid entry.
  class InvalidDecoder final : public ICatalogDocumentDecoder {
   public:
    bool decode(const std::vector<std::uint8_t>&,
                std::vector<CatalogProjectEntry>& entries) override {
      CatalogProjectEntry invalid;
      invalid.summary.id = "bad id";
      entries.push_back(std::move(invalid));
      return true;
    }
  } invalid_decoder;
  CatalogRefreshCoordinator coordinator(f.repository, f.transport, f.verifier,
                                         invalid_decoder);
  assert(coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(coordinator.poll().code == OperationCode::InvalidPackage);
  assert(f.repository.find("old-radio") != nullptr);
}

void testBoundsAreEnforced() {
  Fixture f;
  f.transport.document.assign(
      CatalogRefreshCoordinator::kMaximumDocumentBytes + 1U, 'x');
  assert(f.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(f.coordinator.poll().code == OperationCode::InvalidPackage);
  assert(f.verifier.calls == 0);
  assert(f.repository.find("old-radio") != nullptr);
}

void testTransportFailureAndCancellation() {
  Fixture start_failed;
  start_failed.transport.start_result =
      {OperationCode::NetworkUnavailable, "socket initialization failed"};
  assert(start_failed.coordinator.start(
      "https://catalog.example.invalid/index.json").code ==
      OperationCode::NetworkUnavailable);
  assert(start_failed.transport.cancels == 1);
  assert(start_failed.coordinator.state() == CatalogRefreshState::Failed);
  assert(start_failed.repository.find("old-radio") != nullptr);

  Fixture failed;
  failed.transport.poll_result =
      {OperationCode::NetworkUnavailable, "offline"};
  assert(failed.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  assert(failed.coordinator.poll().code == OperationCode::NetworkUnavailable);
  assert(failed.transport.cancels == 1);
  assert(failed.repository.find("old-radio") != nullptr);

  Fixture cancelled;
  assert(cancelled.coordinator.start("https://catalog.example.invalid/index.json").code ==
         OperationCode::Busy);
  cancelled.coordinator.cancel();
  assert(cancelled.coordinator.state() == CatalogRefreshState::Cancelled);
  assert(cancelled.transport.cancels == 1);
  assert(cancelled.repository.find("old-radio") != nullptr);
}
}  // namespace

int main() {
  testSuccessfulNonBlockingCommit();
  testInvalidEndpointRejectedBeforeNetwork();
  testConcurrentStartRejected();
  testSignatureFailurePreservesPreviousCatalog();
  testDecoderFailurePreservesPreviousCatalog();
  testInvalidDecodedDocumentPreservesPreviousCatalog();
  testBoundsAreEnforced();
  testTransportFailureAndCancellation();
  std::cout << "BOOT HUB signed catalog refresh coordinator tests passed\n";
  return 0;
}
