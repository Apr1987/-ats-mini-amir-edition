#pragma once

#include "catalog_repository.hpp"
#include "project_services.hpp"

#include <string>
#include <vector>

namespace amir::boot_hub {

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
                         std::uint8_t current_board_mask,
                         const IStorageInspector* storage_inspector = nullptr) noexcept;

  OperationResult refresh() override;
  bool list(std::vector<PackageManifest>& output) const override;
  bool listEntries(std::vector<CatalogProjectEntry>& output) const override;
  bool find(std::string_view project_id,
            PackageManifest& output) const override;
  bool loadDetails(std::string_view project_id,
                   CatalogProjectDetails& output) const override;

 private:
  struct CachedManifest {
    std::string project_id;
    PackageManifest manifest;
    bool valid = false;
  };

  bool makeManifest(const CatalogProjectSummary& summary,
                    PackageManifest& output) const;
  const CachedManifest* cachedManifest(std::string_view project_id) const noexcept;
  void synchronizeCacheGeneration() const;
  std::uint32_t maximumInstallableImageBytes() const noexcept;

  CatalogRepository& repository_;
  ICatalogRefreshSource& refresh_source_;
  ICatalogDetailsProvider& details_provider_;
  std::uint8_t current_board_mask_;
  const IStorageInspector* storage_inspector_;
  mutable std::vector<CachedManifest> manifest_cache_;
  mutable std::uint64_t cache_generation_ = 0;
};

}  // namespace amir::boot_hub
