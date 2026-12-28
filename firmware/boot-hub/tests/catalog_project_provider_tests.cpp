#include "catalog_project_provider.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

namespace {
class Details final : public ICatalogDetailsProvider {
 public:
  bool load(std::string_view, CatalogProjectDetails& output) override {
    ++calls;
    output.release_url = release_url;
    output.image_sha256 = digest;
    return true;
  }
  unsigned calls = 0;
  std::string release_url = "https://example.invalid/release.bin";
  std::string digest = std::string(64, 'a');
};
class Refresh final : public ICatalogRefreshSource {
 public:
  OperationResult refresh(CatalogRepository& repository) override {
    ++calls;
    CatalogProjectSummary item;
    item.id = "receiver";
    item.name = "Receiver";
    item.version = "2.0";
    item.image_size = 1024;
    item.board_mask = CatalogBoardOspi;
    item.installable = true;
    repository.replace({item});
    return {OperationCode::Ok, "catalogue refreshed"};
  }
  unsigned calls = 0;
};
}  // namespace

int main() {
  CatalogRepository repository;
  Details details;
  Refresh refresh;
  CatalogProjectProvider provider(repository, refresh, details, CatalogBoardOspi);

  assert(provider.refresh().ok());
  assert(refresh.calls == 1);
  assert(details.calls == 0);

  PackageManifest manifest;
  assert(provider.find("receiver", manifest));
  assert(manifest.identity.version == "2.0");
  assert(manifest.image_size == 1024);
  assert(manifest.package_uri == "https://example.invalid/release.bin");
  assert(manifest.image_sha256 == std::string(64, 'a'));
  assert(details.calls == 1);

  // Repeated find/list calls reuse one validated release manifest rather
  // than refetching details (which may otherwise mean another HTTP request).
  assert(provider.find("receiver", manifest));
  std::vector<PackageManifest> items;
  assert(provider.list(items));
  assert(items.size() == 1);
  assert(details.calls == 1);

  // Refresh invalidates both successful and rejected cache entries.
  details.digest = "malformed";
  assert(provider.refresh().ok());
  assert(!provider.find("receiver", manifest));
  assert(!provider.find("receiver", manifest));
  assert(details.calls == 2);  // negative result is cached too

  details.digest = std::string(64, 'a');
  assert(provider.refresh().ok());
  assert(provider.list(items));
  assert(items.size() == 1);
  assert(items[0].package_uri == "https://example.invalid/release.bin");
  assert(items[0].image_sha256 == std::string(64, 'a'));
  assert(provider.list(items));
  assert(details.calls == 3);

  // Non-HTTPS or malformed release locations are never actionable.
  details.release_url = "http://example.invalid/release.bin";
  CatalogProjectProvider insecure(repository, refresh, details, CatalogBoardOspi);
  assert(!insecure.find("receiver", manifest));
  assert(details.calls == 4);
  details.release_url = "https://example.invalid/release.bin";

  class MissingDetails final : public ICatalogDetailsProvider {
   public:
    bool load(std::string_view, CatalogProjectDetails& output) override {
      ++calls;
      output.release_url = "https://example.invalid/release.bin";
      return true;  // Digest intentionally absent.
    }
    unsigned calls = 0;
  } missing_details;
  CatalogProjectProvider incomplete(repository, refresh, missing_details,
                                    CatalogBoardOspi);
  assert(incomplete.list(items));
  assert(items.empty());
  assert(incomplete.list(items));
  assert(items.empty());
  assert(missing_details.calls == 1);

  CatalogProjectProvider incompatible(repository, refresh, details,
                                      CatalogBoardQspi);
  assert(!incompatible.find("receiver", manifest));
  assert(details.calls == 4);  // Board mismatch is rejected before detail I/O.

  std::cout << "BOOT HUB catalog provider tests passed\n";
  return 0;
}
