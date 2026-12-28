#include "catalog_project_provider.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

namespace {
class Details final : public ICatalogDetailsProvider {
 public:
  bool load(std::string_view, CatalogProjectDetails& output) override {
    output.release_url = "https://example.invalid/release.bin";
    output.image_sha256 = digest;

    return true;
  }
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

  PackageManifest manifest;
  assert(provider.find("receiver", manifest));
  assert(manifest.identity.version == "2.0");
  assert(manifest.image_size == 1024);
  assert(manifest.package_uri == "https://example.invalid/release.bin");
  assert(manifest.image_sha256 == std::string(64, 'a'));

  details.digest = "malformed";
  assert(!provider.find("receiver", manifest));
  details.digest = std::string(64, 'a');

  std::vector<PackageManifest> items;
  assert(provider.list(items));
  assert(items.size() == 1);
  assert(items[0].package_uri == "https://example.invalid/release.bin");
  assert(items[0].image_sha256 == std::string(64, 'a'));

  // Missing release metadata must hide the row from the actionable package
  // list instead of returning a manifest that the installer cannot verify.
  class MissingDetails final : public ICatalogDetailsProvider {
   public:
    bool load(std::string_view, CatalogProjectDetails& output) override {
      output.release_url = "https://example.invalid/release.bin";
      return true;
    }
  } missing_details;
  CatalogProjectProvider incomplete(repository, refresh, missing_details,
                                    CatalogBoardOspi);
  assert(incomplete.list(items));
  assert(items.empty());

  CatalogProjectProvider incompatible(repository, refresh, details, CatalogBoardQspi);
  assert(!incompatible.find("receiver", manifest));

  std::cout << "BOOT HUB catalog provider tests passed\n";
  return 0;
}
