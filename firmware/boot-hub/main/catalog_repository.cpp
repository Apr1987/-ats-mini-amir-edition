#include "catalog_repository.hpp"

#include <utility>

namespace amir::boot_hub {

void CatalogRepository::replace(
    std::vector<CatalogProjectSummary> summaries) {
  summaries_ = std::move(summaries);
}

void CatalogRepository::clear() {
  summaries_.clear();
  summaries_.shrink_to_fit();
}

const CatalogProjectSummary* CatalogRepository::at(
    std::size_t index) const noexcept {
  return index < summaries_.size() ? &summaries_[index] : nullptr;
}

const CatalogProjectSummary* CatalogRepository::find(
    std::string_view project_id) const noexcept {
  if (project_id.empty()) return nullptr;
  for (const auto& summary : summaries_) {
    if (summary.id == project_id) return &summary;
  }
  return nullptr;
}

bool CatalogRepository::loadDetails(
    std::string_view project_id, ICatalogDetailsProvider& provider,
    CatalogProjectDetails& output) const {
  output = {};
  if (find(project_id) == nullptr) return false;
  if (provider.load(project_id, output)) return true;
  output = {};
  return false;
}

}  // namespace amir::boot_hub
