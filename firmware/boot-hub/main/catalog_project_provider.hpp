#pragma once

#include "catalog_repository.hpp"
#include "project_services.hpp"

#include <string>
#include <vector>

namespace amir::boot_hub {

// Existing catalog refresh/fetch implementation plugs into this narrow port.
// It owns networking and parsing; this adapter only exposes validated cached
// summaries through the project-management API.
class ICatalogRefreshSource {
 public:
  virtual ~ICatalogRefreshSource() = default;
  virtual OperationResult refresh(CatalogRepository& repository) = 0;
};

class CatalogProjectProvider final : public ICatalogProvider {
 public:
  CatalogProjectProvider(CatalogRepository& repository,
                         ICatalogRefreshSource& refresh_source,
                         ICatalogDetailsProvider& details_provider,
                         std::uint8_t current_board_mask) noexcept;

  OperationResult refresh() override;
  bool list(std::vector<PackageManifest>& output) const override;
  bool find(std::string_view project_id,
            PackageManifest& output) const override;

 private:
  struct CachedManifest {
    std::string project_id;
    PackageManifest manifest;
    bool valid = false;
  };

  bool makeManifest(const CatalogProjectSummary& summary,
                    PackageManifest& output) const;
  const CachedManifest* cachedManifest(std::string_view project_id) const noexcept;

  CatalogRepository& repository_;
  ICatalogRefreshSource& refresh_source_;
  ICatalogDetailsProvider& details_provider_;
  std::uint8_t current_board_mask_;
  // Cache is bounded by the current catalog's unique project IDs and is
  // invalidated on every refresh attempt, including failed refreshes.
  mutable std::vector<CachedManifest> manifest_cache_;
};

}  // namespace amir::boot_hub
