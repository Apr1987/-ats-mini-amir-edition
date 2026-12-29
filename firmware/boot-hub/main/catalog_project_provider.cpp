#include "catalog_project_provider.hpp"

#include <utility>

namespace amir::boot_hub {

CatalogProjectProvider::CatalogProjectProvider(
    CatalogRepository& repository, ICatalogRefreshSource& refresh_source,
    ICatalogDetailsProvider& details_provider,
    std::uint8_t current_board_mask,
    const IStorageInspector* storage_inspector) noexcept
    : repository_(repository),
      refresh_source_(refresh_source),
      details_provider_(details_provider),
      current_board_mask_(current_board_mask),
      storage_inspector_(storage_inspector),
      cache_generation_(repository.generation()) {}

OperationResult CatalogProjectProvider::refresh() {
  manifest_cache_.clear();
  const OperationResult result = refresh_source_.refresh(repository_);
  cache_generation_ = repository_.generation();
  return result;
}

std::uint32_t CatalogProjectProvider::maximumInstallableImageBytes() const noexcept {
  if (storage_inspector_ == nullptr) return CatalogRepository::kMaxImageBytes;
  StorageSnapshot snapshot{};
  if (!storage_inspector_->snapshot(snapshot)) return 0U;
  return static_cast<std::uint32_t>(
      snapshot.largest_free_extent < CatalogRepository::kMaxImageBytes
          ? snapshot.largest_free_extent
          : CatalogRepository::kMaxImageBytes);
}

void CatalogProjectProvider::synchronizeCacheGeneration() const {
  if (cache_generation_ == repository_.generation()) return;
  manifest_cache_.clear();
  cache_generation_ = repository_.generation();
}

const CatalogProjectProvider::CachedManifest*
CatalogProjectProvider::cachedManifest(std::string_view project_id) const noexcept {
  for (const auto& entry : manifest_cache_) {
    if (entry.project_id == project_id) return &entry;
  }
  return nullptr;
}

bool CatalogProjectProvider::makeManifest(
    const CatalogProjectSummary& summary, PackageManifest& output) const {
  output = {};
  if (summary.id.empty() || summary.name.empty() || summary.name.size() > 48 ||
      summary.version.empty() || summary.version.size() > 24 ||
      summary.image_size == 0 ||
      summary.image_size > maximumInstallableImageBytes() ||
      !summary.installable || current_board_mask_ == CatalogBoardNone ||
      (summary.board_mask & ~CatalogRepository::kKnownBoardMask) != 0 ||
      (summary.board_mask & current_board_mask_) == 0) return false;

  synchronizeCacheGeneration();
  if (const auto* cached = cachedManifest(summary.id)) {
    if (!cached->valid) return false;
    output = cached->manifest;
    return true;
  }

  CachedManifest cache_entry;
  cache_entry.project_id = summary.id;
  CatalogProjectDetails details;
  if (!repository_.loadDetails(summary.id, details_provider_, details)) {
    // Cache transient provider failures for this repository generation too.
    // Repeated UI snapshots must not trigger an unbounded request storm.
    manifest_cache_.push_back(std::move(cache_entry));
    return false;
  }

  PackageManifest candidate;
  candidate.identity.id = summary.id;
  candidate.identity.name = summary.name;
  candidate.identity.version = summary.version;
  candidate.image_size = summary.image_size;
  candidate.compatible_board_mask = summary.board_mask;
  candidate.package_uri = details.release_url;
  candidate.image_sha256 = details.image_sha256;

  cache_entry.valid = CatalogRepository::validHttpsUrl(candidate.package_uri) &&
                      CatalogRepository::validSha256(candidate.image_sha256);
  if (cache_entry.valid) {
    cache_entry.manifest = candidate;
    output = std::move(candidate);
  }
  manifest_cache_.push_back(std::move(cache_entry));
  return manifest_cache_.back().valid;
}

bool CatalogProjectProvider::list(
    std::vector<PackageManifest>& output) const {
  output.clear();
  output.reserve(repository_.size());
  for (std::size_t i = 0; i < repository_.size(); ++i) {
    const auto* summary = repository_.at(i);
    if (summary == nullptr) continue;
    PackageManifest manifest;
    if (!makeManifest(*summary, manifest)) continue;
    output.push_back(std::move(manifest));
  }
  return true;
}

bool CatalogProjectProvider::listEntries(
    std::vector<CatalogProjectEntry>& output) const {
  output.clear();
  output.reserve(repository_.size());
  for (std::size_t i = 0; i < repository_.size(); ++i) {
    const auto* summary = repository_.at(i);
    if (summary == nullptr) continue;
    CatalogProjectEntry entry;
    entry.summary = *summary;
    CatalogProjectDetails details;
    if (repository_.loadDetails(summary->id, details_provider_, details)) {
      if (details.maintainer.empty()) details.maintainer = "Unknown";
      if (!details.repository_url.empty() &&
          !CatalogRepository::validHttpsUrl(details.repository_url))
        details.repository_url.clear();
      if (!details.notes_url.empty() &&
          !CatalogRepository::validHttpsUrl(details.notes_url))
        details.notes_url.clear();
      if (!details.release_url.empty() &&
          !CatalogRepository::validHttpsUrl(details.release_url))
        details.release_url.clear();
      if (!details.image_sha256.empty() &&
          !CatalogRepository::validSha256(details.image_sha256))
        details.image_sha256.clear();
      entry.details = std::move(details);
    } else {
      entry.details.maintainer = "Unknown";
      entry.summary.installable = false;
    }
    if (entry.summary.installable &&
        (entry.summary.image_size == 0U ||
         entry.summary.image_size > maximumInstallableImageBytes() ||
         !CatalogRepository::validHttpsUrl(entry.details.release_url) ||
         !CatalogRepository::validSha256(entry.details.image_sha256) ||
         entry.summary.version.empty()))
      entry.summary.installable = false;
    output.push_back(std::move(entry));
  }
  return true;
}

bool CatalogProjectProvider::find(std::string_view project_id,
                                  PackageManifest& output) const {
  output = {};
  const auto* summary = repository_.find(project_id);
  return summary != nullptr && makeManifest(*summary, output);
}

bool CatalogProjectProvider::loadDetails(
    std::string_view project_id, CatalogProjectDetails& output) const {
  output = {};
  if (repository_.find(project_id) == nullptr) return false;
  return repository_.loadDetails(project_id, details_provider_, output);
}

}  // namespace amir::boot_hub
