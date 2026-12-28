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

  bool load(std::string_view project_id,
            CatalogProjectDetails& output) override {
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
                                     bool featured) {
  CatalogProjectSummary item;
  item.id = std::move(id);
  item.name = std::move(name);
  item.version = "1.0";
  item.board_mask = CatalogBoardOspi;
  item.featured = featured;
  item.installable = true;
  return item;
}

int main() {
  CatalogRepository repository;
  const auto initial_generation = repository.generation();
  std::vector<CatalogProjectSummary> items;
  items.reserve(1000);
  for (int i = 0; i < 1000; ++i) {
    items.push_back(summary("project-" + std::to_string(i),
                            "Project " + std::to_string(i), i < 10));
  }
  repository.replace(std::move(items));
  assert(repository.generation() == initial_generation + 1);
  assert(repository.size() == 1000);
  assert(repository.at(0) != nullptr);
  assert(repository.at(1000) == nullptr);
  assert(repository.find("project-500") != nullptr);
  assert(repository.find("missing") == nullptr);

  FakeDetailsProvider provider;
  CatalogProjectDetails details;
  assert(provider.calls == 0);
  assert(repository.loadDetails("project-500", provider, details));
  assert(provider.calls == 1);
  assert(provider.requested_id == "project-500");
  assert(details.description.find("selected") != std::string::npos);

  details.description = "stale";
  assert(!repository.loadDetails("not-in-catalog", provider, details));
  assert(provider.calls == 1);
  assert(details.description.empty());

  provider.succeed = false;
  details.description = "stale";
  assert(!repository.loadDetails("project-500", provider, details));
  assert(provider.calls == 2);
  assert(details.description.empty());

  const auto before_clear = repository.generation();
  repository.clear();
  assert(repository.generation() == before_clear + 1);
  assert(repository.empty());
  assert(repository.at(0) == nullptr);
  return 0;
}
