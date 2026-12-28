#include "catalog_repository.hpp"

#include <algorithm>
#include <utility>

namespace amir::boot_hub {

void CatalogRepository::replace(
    std::vector<CatalogProjectSummary> summaries) {
  summaries_ = std::move(summaries);
  ++generation_;
}

void CatalogRepository::sortFeaturedFirst() {
  const bool grouped = std::is_partitioned(
      summaries_.begin(), summaries_.end(),
      [](const CatalogProjectSummary& item) { return item.featured; });
  if (!grouped) {
    std::stable_sort(summaries_.begin(), summaries_.end(),
                     [](const CatalogProjectSummary& a,
                        const CatalogProjectSummary& b) {
                       return a.featured && !b.featured;
                     });
  }
}

std::size_t CatalogRepository::indexOf(std::string_view project_id) const noexcept {
  for (std::size_t i = 0; i < summaries_.size(); ++i) {
    if (summaries_[i].id == project_id) return i;
  }
  return static_cast<std::size_t>(-1);
}

void CatalogRepository::clear() {
  summaries_.clear();
  summaries_.shrink_to_fit();
  ++generation_;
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
