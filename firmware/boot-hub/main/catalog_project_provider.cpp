#include "catalog_project_provider.hpp"

#include <utility>

namespace amir::boot_hub {
namespace {

OperationResult failure(OperationCode code, const char* message) {
  return {code, message};
}

}  // namespace

CatalogProjectProvider::CatalogProjectProvider(
    CatalogRepository& repository, ICatalogRefreshSource& refresh_source,
    ICatalogDetailsProvider& details_provider,
    std::uint8_t current_board_mask) noexcept
    : repository_(repository),
      refresh_source_(refresh_source),
      details_provider_(details_provider),
      current_board_mask_(current_board_mask) {}

OperationResult CatalogProjectProvider::refresh() {
  return refresh_source_.refresh(repository_);
}

bool CatalogProjectProvider::makeManifest(
    const CatalogProjectSummary& summary, PackageManifest& output) const {
  output = {};
  if (summary.id.empty() || summary.image_size == 0) return false;

  CatalogProjectDetails details;
  if (!repository_.loadDetails(summary.id, details_provider_, details))
    return false;

  output.identity.id = summary.id;
  output.identity.name = summary.name;
  output.identity.version = summary.version;
  output.image_size = summary.image_size;
  output.compatible_board_mask = summary.board_mask;
  output.package_uri = details.release_url;
  output.image_sha256.clear();  // Populated by package metadata before install.

  const bool board_matches =
      (summary.board_mask & current_board_mask_) != 0;
  return board_matches && summary.installable && !output.package_uri.empty();
}

bool CatalogProjectProvider::list(
    std::vector<PackageManifest>& output) const {
  output.clear();
  output.reserve(repository_.size());
  for (std::size_t i = 0; i < repository_.size(); ++i) {
    const auto* summary = repository_.at(i);
    if (summary == nullptr) continue;
    PackageManifest manifest;
    if (makeManifest(*summary, manifest)) output.push_back(std::move(manifest));
  }
  return true;
}

bool CatalogProjectProvider::find(std::string_view project_id,
                                  PackageManifest& output) const {
  output = {};
  const auto* summary = repository_.find(project_id);
  return summary != nullptr && makeManifest(*summary, output);
}

}  // namespace amir::boot_hub
