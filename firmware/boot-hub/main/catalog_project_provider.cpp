#include "catalog_project_provider.hpp"

#include <utility>

namespace amir::boot_hub {
namespace {

bool validSha256(std::string_view digest) {
  if (digest.size() != 64) return false;
  for (const char ch : digest) {
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
          (ch >= 'A' && ch <= 'F'))) return false;
  }
  return true;
}

bool validHttpsUri(std::string_view uri) {
  constexpr std::string_view prefix = "https://";
  if (uri.size() <= prefix.size() || uri.substr(0, prefix.size()) != prefix)
    return false;
  const std::size_t host_end = uri.find_first_of("/?#", prefix.size());
  const std::string_view authority = uri.substr(
      prefix.size(), host_end == std::string_view::npos
                         ? uri.size() - prefix.size()
                         : host_end - prefix.size());
  if (authority.empty() || authority.front() == '.' || authority.back() == '.' ||
      authority.find('@') != std::string_view::npos ||
      authority.find('\\') != std::string_view::npos) return false;

  const std::size_t colon = authority.rfind(':');
  const std::string_view host = colon == std::string_view::npos
                                    ? authority : authority.substr(0, colon);
  if (host.empty()) return false;
  for (const unsigned char ch : host) {
    const bool valid = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                       (ch >= '0' && ch <= '9') || ch == '.' || ch == '-';
    if (!valid) return false;
  }
  if (colon != std::string_view::npos) {
    const std::string_view port = authority.substr(colon + 1);
    if (port.empty()) return false;
    unsigned value = 0;
    for (const char ch : port) {
      if (ch < '0' || ch > '9') return false;
      value = value * 10U + static_cast<unsigned>(ch - '0');
      if (value > 65535U) return false;
    }
    if (value == 0) return false;
  }
  for (const unsigned char ch : uri) {
    if (ch <= 0x20U || ch == 0x7fU) return false;
  }
  return true;
}

}  // namespace

CatalogProjectProvider::CatalogProjectProvider(
    CatalogRepository& repository, ICatalogRefreshSource& refresh_source,
    ICatalogDetailsProvider& details_provider,
    std::uint8_t current_board_mask) noexcept
    : repository_(repository),
      refresh_source_(refresh_source),
      details_provider_(details_provider),
      current_board_mask_(current_board_mask),
      cache_generation_(repository.generation()) {}

OperationResult CatalogProjectProvider::refresh() {
  manifest_cache_.clear();
  const OperationResult result = refresh_source_.refresh(repository_);
  cache_generation_ = repository_.generation();
  return result;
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
      summary.image_size > CatalogRepository::kMaxImageBytes ||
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

  cache_entry.valid = validHttpsUri(candidate.package_uri) &&
                      validSha256(candidate.image_sha256);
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
