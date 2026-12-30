#include "catalog_repository.hpp"

#include <cassert>
#include <string>
#include <vector>

using namespace amir::boot_hub;

class FakeDetailsProvider final : public ICatalogDetailsProvider {
 public:
  int calls = 0;
  std::string requested_id;
  bool succeed = true;
  bool load(std::string_view project_id, CatalogProjectDetails& output) override {
    ++calls;
    requested_id.assign(project_id);
    if (!succeed) return false;
    output.maintainer = "Community";
    output.description = "Loaded only for the selected project.";
    output.repository_url = "https://example.invalid/project";
    return true;
  }
};

static CatalogProjectSummary summary(std::string id, std::string name,
                                     bool featured, std::uint16_t priority = 0) {
  CatalogProjectSummary item;
  item.id = std::move(id);
  item.name = std::move(name);
  item.version = "1.0";
  item.board_mask = CatalogBoardOspi;
  item.featured = featured;
  item.installable = true;
  item.priority = priority;
  item.image_size = 4096;
  return item;
}

static CatalogProjectEntry entry(std::string id, bool featured,
                                 std::uint16_t priority = 0) {
  CatalogProjectEntry value;
  value.summary = summary(std::move(id), "Project", featured, priority);
  value.details.maintainer = "Community";
  value.details.repository_url = "https://example.invalid/project";
  value.details.release_url = "https://example.invalid/release.bin";
  value.details.image_sha256 = std::string(64, 'a');
  return value;
}

int main() {
  // HTTPS authority parsing is a trust boundary for catalog and package URLs.
  assert(CatalogRepository::validHttpsUrl("https://example.invalid/path?x=1#release"));
  assert(CatalogRepository::validHttpsUrl("https://example.invalid:443/package.bin"));
  assert(!CatalogRepository::validHttpsUrl("http://example.invalid/file"));
  assert(!CatalogRepository::validHttpsUrl("https:///missing-host"));
  assert(!CatalogRepository::validHttpsUrl("https://user@example.invalid/file"));
  assert(!CatalogRepository::validHttpsUrl("https://example.invalid:/file"));
  assert(!CatalogRepository::validHttpsUrl("https://example.invalid:0/file"));
  assert(!CatalogRepository::validHttpsUrl("https://example.invalid:65536/file"));
  assert(!CatalogRepository::validHttpsUrl("https://-bad.example/file"));
  assert(!CatalogRepository::validHttpsUrl("https://bad-.example/file"));
  assert(!CatalogRepository::validHttpsUrl("https://bad..example/file"));
  assert(!CatalogRepository::validHttpsUrl("https://bad host.example/file"));
  assert(!CatalogRepository::validHttpsUrl("https://example.invalid\\\\evil"));
  assert(!CatalogRepository::validHttpsUrl("https://example.invalid\\nheader"));

  CatalogRepository repository;
  const auto initial_generation = repository.generation();

  std::vector<CatalogProjectEntry> document;
  document.push_back(entry("project-regular", false, 10));
  document.push_back(entry("project-featured-low", true, 1));
  document.push_back(entry("project-high-priority", false, 900));
  assert(repository.replaceDocument(std::move(document)));
  assert(repository.generation() == initial_generation + 1);
  assert(repository.size() == 3);
  assert(repository.at(0)->id == "project-featured-low");
  assert(repository.at(1)->id == "project-high-priority");
  assert(repository.at(2)->id == "project-regular");

  CatalogProjectDetails loaded;
  assert(repository.load("project-featured-low", loaded));
  assert(loaded.release_url == "https://example.invalid/release.bin");
  assert(repository.load("project-high-priority", loaded));
  assert(loaded.image_sha256 == std::string(64, 'a'));

  std::vector<CatalogProjectEntry> invalid;
  invalid.push_back(entry(std::string("a") + std::string(31, 'b'), false));
  assert(!repository.replaceDocument(std::move(invalid)));

  const auto before_invalid = repository.generation();
  invalid.clear();
  invalid.push_back(entry("duplicate", false));
  invalid.push_back(entry("duplicate", true));
  assert(!repository.replaceDocument(std::move(invalid)));
  assert(repository.generation() == before_invalid);
  assert(repository.size() == 3);
  assert(repository.find("project-featured-low") != nullptr);

  invalid.clear();
  auto oversized = entry("oversized-image", false);
  oversized.summary.image_size = CatalogRepository::kMaxImageBytes + 1;
  invalid.push_back(std::move(oversized));
  assert(!repository.replaceDocument(std::move(invalid)));
  assert(repository.generation() == before_invalid);

  invalid.clear();
  auto unaligned_image = entry("unaligned-image", false);
  unaligned_image.summary.image_size = 5U;
  invalid.push_back(std::move(unaligned_image));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto invalid_priority = entry("invalid-priority", false);
  invalid_priority.summary.priority = 1001U;
  invalid.push_back(std::move(invalid_priority));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto unknown_board = entry("unknown-board", false);
  unknown_board.summary.board_mask = 0x80;
  invalid.push_back(std::move(unknown_board));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto insecure = entry("insecure-url", false);
  insecure.details.release_url = "http://example.invalid/file.bin";
  invalid.push_back(std::move(insecure));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto oversized_url = entry("oversized-url", false);
  oversized_url.details.release_url = "https://example.invalid/" + std::string(600, 'x');
  invalid.push_back(std::move(oversized_url));
  assert(!repository.replaceDocument(std::move(invalid)));
  assert(repository.generation() == before_invalid);

  invalid.clear();
  auto malformed_optional_release = entry("malformed-optional-release", false);
  malformed_optional_release.summary.installable = false;
  malformed_optional_release.details.release_url = "https://bad host/file.bin";
  invalid.push_back(std::move(malformed_optional_release));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto malformed_optional_digest = entry("malformed-optional-digest", false);
  malformed_optional_digest.summary.installable = false;
  malformed_optional_digest.details.image_sha256 = "not-a-sha256";
  invalid.push_back(std::move(malformed_optional_digest));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto missing_repository = entry("missing-repository", false);
  missing_repository.details.repository_url.clear();
  invalid.push_back(std::move(missing_repository));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto missing_version = entry("missing-version", false);
  missing_version.summary.version.clear();
  invalid.push_back(std::move(missing_version));
  assert(!repository.replaceDocument(std::move(invalid)));

  invalid.clear();
  auto missing_digest = entry("missing-digest", false);
  missing_digest.details.image_sha256.clear();
  invalid.push_back(std::move(missing_digest));
  assert(!repository.replaceDocument(std::move(invalid)));

  FakeDetailsProvider provider;
  CatalogProjectDetails details;
  assert(repository.loadDetails("project-featured-low", provider, details));
  assert(provider.calls == 1);
  assert(provider.requested_id == "project-featured-low");
  assert(details.description.find("selected") != std::string::npos);

  details.description = "stale";
  assert(!repository.loadDetails("not-in-catalog", provider, details));
  assert(provider.calls == 1);
  assert(details.description.empty());

  provider.succeed = false;
  details.description = "stale";
  assert(!repository.loadDetails("project-featured-low", provider, details));
  assert(provider.calls == 2);
  assert(details.description.empty());

  repository.replace({
      summary("legacy-low", "Legacy low", false, 10),
      summary("legacy-high", "Legacy high", false, 900),
      summary("legacy-featured", "Legacy featured", true, 1)});
  assert(repository.size() == 3);
  assert(repository.at(0)->id == "legacy-featured");
  assert(repository.at(1)->id == "legacy-high");
  assert(repository.at(2)->id == "legacy-low");
  assert(!repository.load("legacy-high", loaded)); // Summary-only replace clears stale details.

  const auto before_clear = repository.generation();
  repository.clear();
  assert(repository.generation() == before_clear + 1);
  assert(repository.empty());
  assert(repository.at(0) == nullptr);
  return 0;
}
