#include "catalog_project_provider.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

namespace {
class Details final : public ICatalogDetailsProvider {
 public:
  bool load(std::string_view, CatalogProjectDetails& output) override {
    ++calls;
    if (!succeed) return false;
    output.release_url = release_url;
    output.image_sha256 = digest;
    return true;
  }
  unsigned calls = 0;
  bool succeed = true;
  std::string release_url = "https://example.invalid/release.bin";
  std::string digest = std::string(64, 'a');
};
class Capacity final : public IStorageInspector {
 public:
  bool snapshot(StorageSnapshot& output) const override {
    if (!available) return false;
    output = {};
    output.largest_free_extent = largest;
    return true;
  }
  std::uint64_t largest = 4096;
  bool available = true;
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

  assert(provider.find("receiver", manifest));
  std::vector<PackageManifest> items;
  assert(provider.list(items));
  assert(items.size() == 1);
  assert(details.calls == 1);

  details.digest = "malformed";
  assert(provider.refresh().ok());
  assert(!provider.find("receiver", manifest));
  assert(!provider.find("receiver", manifest));
  assert(details.calls == 2);

  details.digest = std::string(64, 'a');
  assert(provider.refresh().ok());
  assert(provider.list(items));
  assert(items.size() == 1);
  assert(provider.list(items));
  assert(details.calls == 3);

  CatalogProjectSummary changed = *repository.at(0);
  changed.version = "3.0";
  repository.replace({changed});
  assert(provider.find("receiver", manifest));
  assert(manifest.identity.version == "3.0");
  assert(details.calls == 4);

  details.succeed = false;
  assert(provider.refresh().ok());
  assert(!provider.find("receiver", manifest));
  assert(!provider.find("receiver", manifest));
  assert(provider.list(items));
  assert(items.empty());
  assert(details.calls == 5);  // Failed detail fetch is negatively cached.

  details.succeed = true;
  assert(provider.refresh().ok());  // Refresh clears negative cache.
  assert(provider.find("receiver", manifest));
  assert(details.calls == 6);

  details.release_url = "http://example.invalid/release.bin";
  CatalogProjectProvider insecure(repository, refresh, details, CatalogBoardOspi);
  assert(!insecure.find("receiver", manifest));
  assert(details.calls == 7);
  details.release_url = "https://example.invalid/release.bin";

  details.release_url = "https://user@example.invalid/release.bin";
  CatalogProjectProvider userinfo(repository, refresh, details, CatalogBoardOspi);
  assert(!userinfo.find("receiver", manifest));
  assert(details.calls == 8);

  details.release_url = "https://example.invalid:bad/release.bin";
  CatalogProjectProvider bad_port(repository, refresh, details, CatalogBoardOspi);
  assert(!bad_port.find("receiver", manifest));
  assert(details.calls == 9);

  details.release_url = "https://example.invalid:999999999999999999999999/release.bin";
  CatalogProjectProvider overflow_port(repository, refresh, details, CatalogBoardOspi);
  assert(!overflow_port.find("receiver", manifest));
  assert(details.calls == 10);

  details.release_url = "https://-invalid.example/release.bin";
  CatalogProjectProvider invalid_host(repository, refresh, details, CatalogBoardOspi);
  assert(!invalid_host.find("receiver", manifest));
  assert(details.calls == 11);

  class MissingDetails final : public ICatalogDetailsProvider {
   public:
    bool load(std::string_view, CatalogProjectDetails& output) override {
      ++calls;
      output.release_url = "https://example.invalid/release.bin";
      return true;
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
  std::vector<CatalogProjectEntry> incomplete_display;
  assert(incomplete.listEntries(incomplete_display));
  assert(incomplete_display.size() == 1);
  assert(!incomplete_display.front().summary.installable);
  assert(incomplete_display.front().details.maintainer == "Unknown");

  CatalogProjectProvider incompatible(repository, refresh, details,
                                      CatalogBoardQspi);
  assert(!incompatible.find("receiver", manifest));
  assert(details.calls == 11);

  // Display enumeration includes informational entries that cannot be
  // converted into installable PackageManifest objects.
  class MixedRefresh final : public ICatalogRefreshSource {
   public:
    OperationResult refresh(CatalogRepository& target) override {
      CatalogProjectSummary installable;
      installable.id = "installable";
      installable.name = "Installable";
      installable.version = "1.0";
      installable.image_size = 2048;
      installable.board_mask = CatalogBoardOspi;
      installable.installable = true;
      CatalogProjectSummary informational;
      informational.id = "informational";
      informational.name = "Informational";
      informational.board_mask = CatalogBoardOspi;
      informational.installable = false;
      informational.usb_only = true;
      target.replace({informational, installable});
      return {OperationCode::Ok, "mixed catalogue"};
    }
  } mixed_refresh;
  CatalogRepository mixed_repository;
  Details mixed_details;
  CatalogProjectProvider mixed_provider(mixed_repository, mixed_refresh,
                                        mixed_details, CatalogBoardOspi);
  assert(mixed_provider.refresh().ok());
  std::vector<CatalogProjectEntry> display_entries;
  assert(mixed_provider.listEntries(display_entries));
  assert(display_entries.size() == 2);
  assert(mixed_repository.find("informational") != nullptr);
  bool found_informational = false;
  for (const auto& display_entry : display_entries) {
    if (display_entry.summary.id == "informational") {
      found_informational = true;
      assert(!display_entry.summary.installable);
      assert(display_entry.summary.usb_only);
      assert(display_entry.summary.name == "Informational");
    }
  }
  assert(found_informational);
  std::vector<PackageManifest> installable_only;
  assert(mixed_provider.list(installable_only));
  assert(installable_only.size() == 1);
  assert(installable_only.front().identity.id == "installable");

  // Installability follows live contiguous flash capacity and is checked
  // before the manifest cache, so an install cannot remain advertised after
  // another project consumes the available extent.
  CatalogRepository capacity_repository;
  Details capacity_details;
  Refresh capacity_refresh;
  Capacity capacity;
  CatalogProjectProvider capacity_provider(
      capacity_repository, capacity_refresh, capacity_details,
      CatalogBoardOspi, &capacity);
  assert(capacity_provider.refresh().ok());
  assert(capacity_provider.find("receiver", manifest));
  capacity.largest = 512U;
  assert(!capacity_provider.find("receiver", manifest));
  std::vector<CatalogProjectEntry> capacity_entries;
  assert(capacity_provider.listEntries(capacity_entries));
  assert(capacity_entries.size() == 1U);
  assert(!capacity_entries.front().summary.installable);
  capacity.largest = 4096U;
  assert(capacity_provider.find("receiver", manifest));
  capacity.available = false;
  assert(!capacity_provider.find("receiver", manifest));

  std::cout << "BOOT HUB catalog provider tests passed\n";
  return 0;
}
