#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace amir::boot_hub {

enum CatalogBoard : std::uint8_t {
  CatalogBoardNone = 0,
  CatalogBoardOspi = 1U << 0U,
  CatalogBoardQspi = 1U << 1U,
  CatalogBoardLilygoTEmbed = 1U << 2U
};

// Compact fields required to render and filter a catalog row.
struct CatalogProjectSummary {
  std::string id;
  std::string name;
  std::string version;
  std::uint32_t image_size = 0;
  std::uint32_t slot_capacity = 0;
  std::uint8_t board_mask = CatalogBoardNone;
  bool featured = false;
  bool installable = false;
};

// Heavy or rarely displayed metadata is fetched only on demand.
struct CatalogProjectDetails {
  std::string maintainer;
  std::string description;
  std::string repository_url;
  std::string release_url;
  std::string image_sha256;
  std::string notes_url;
  std::string availability_note;
  std::string usb_reason;
};

class ICatalogDetailsProvider {
 public:
  virtual ~ICatalogDetailsProvider() = default;
  virtual bool load(std::string_view project_id,
                    CatalogProjectDetails& output) = 0;
};

class CatalogRepository {
 public:
  void replace(std::vector<CatalogProjectSummary> summaries);
  void clear();
  void sortFeaturedFirst();
  std::size_t indexOf(std::string_view project_id) const noexcept;

  std::size_t size() const noexcept { return summaries_.size(); }
  bool empty() const noexcept { return summaries_.empty(); }
  const CatalogProjectSummary* at(std::size_t index) const noexcept;
  const CatalogProjectSummary* find(std::string_view project_id) const noexcept;

  // Does not cache details. The caller owns the returned data and should
  // release it when leaving the detail view.
  bool loadDetails(std::string_view project_id,
                   ICatalogDetailsProvider& provider,
                   CatalogProjectDetails& output) const;

 private:
  std::vector<CatalogProjectSummary> summaries_;
};

}  // namespace amir::boot_hub
