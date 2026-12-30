#include "catalog_project_provider.hpp"

#include <cassert>
#include <string>
#include <utility>
#include <vector>

using namespace amir::boot_hub;

class CompleteRefresh final : public ICatalogRefreshSource {
 public:
  OperationResult refresh(CatalogRepository& repository) override {
    ++calls;
    CatalogProjectEntry entry;
    entry.summary.id = "ats-mini-community";
    entry.summary.name = "ATS Mini Community";
    entry.summary.version = "4.2";
    entry.summary.image_size = 512 * 1024;
    entry.summary.board_mask = CatalogBoardOspi;
    entry.summary.installable = true;
    entry.summary.featured = true;
    entry.details.maintainer = "Community";
    entry.details.description = "Validated release";
    entry.details.repository_url = "https://example.invalid/repository";
    entry.details.release_url = "https://example.invalid/release.bin";
    entry.details.image_sha256 = std::string(64, 'b');
    if (!repository.replaceDocument({std::move(entry)})) {
      return {OperationCode::InvalidPackage, "catalogue document rejected"};
    }
    return {OperationCode::Ok, "catalogue document committed"};
  }
  unsigned calls = 0;
};

int main() {
  CatalogRepository repository;
  CompleteRefresh refresh;
  CatalogProjectProvider provider(repository, refresh, repository,
                                  CatalogBoardOspi);
  const auto result = provider.refresh();
  assert(result.ok());
  assert(refresh.calls == 1);
  assert(repository.size() == 1);

  std::vector<PackageManifest> manifests;
  assert(provider.list(manifests));
  assert(manifests.size() == 1);
  assert(manifests[0].identity.id == "ats-mini-community");
  assert(manifests[0].identity.version == "4.2");
  assert(manifests[0].image_size == 512 * 1024);
  assert(manifests[0].package_uri == "https://example.invalid/release.bin");
  assert(manifests[0].image_sha256 == std::string(64, 'b'));

  PackageManifest found;
  assert(provider.find("ats-mini-community", found));
  assert(found.identity.name == "ATS Mini Community");

  CatalogProjectEntry bad;
  bad.summary.id = "bad-id";
  bad.summary.name = "Broken";
  bad.summary.installable = true;
  bad.summary.image_size = 1;
  bad.summary.board_mask = CatalogBoardOspi;
  bad.details.release_url = "http://insecure.invalid/file.bin";
  bad.details.image_sha256 = std::string(64, 'b');
  const auto generation = repository.generation();
  assert(!repository.replaceDocument({std::move(bad)}));
  assert(repository.generation() == generation);
  assert(provider.find("ats-mini-community", found));
  assert(found.identity.version == "4.2");
  return 0;
}
