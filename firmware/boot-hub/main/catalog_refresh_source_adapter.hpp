#pragma once

#include "catalog_project_provider.hpp"
#include "catalog_refresh_coordinator.hpp"

#include <string>
#include <utility>

namespace amir::boot_hub {

// Bridges the asynchronous signed-catalog state machine to the existing
// catalog provider port. refresh() only starts work; poll() is called by the
// application loop and never blocks the UI task.
class CatalogRefreshSourceAdapter final : public ICatalogRefreshSource {
 public:
  CatalogRefreshSourceAdapter(CatalogRefreshCoordinator& coordinator,
                              std::string catalog_url)
      : coordinator_(coordinator), catalog_url_(std::move(catalog_url)) {}

  OperationResult refresh(CatalogRepository&) override {
    if (catalog_url_.empty())
      return {OperationCode::NetworkUnavailable,
              "Catalog URL is not configured."};
    return coordinator_.start(catalog_url_);
  }

  OperationResult poll() { return coordinator_.poll(); }
  bool inProgress() const noexcept {
    return coordinator_.state() == CatalogRefreshState::InProgress;
  }
  CatalogRefreshState state() const noexcept { return coordinator_.state(); }
  bool configured() const noexcept { return !catalog_url_.empty(); }

 private:
  CatalogRefreshCoordinator& coordinator_;
  std::string catalog_url_;
};

}  // namespace amir::boot_hub
