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

struct CatalogProjectSummary {
  std::string id;
  std::string name;
  std::string version;
  std::uint32_t image_size = 0;
  std::uint32_t slot_capacity = 0;
  std::uint8_t board_mask = CatalogBoardNone;
  bool featured = false;
  bool installable = false;
  bool usb_only = false;
  std::uint16_t priority = 0;
};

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

struct CatalogProjectEntry {
  CatalogProjectSummary summary;
  CatalogProjectDetails details;
};

class ICatalogDetailsProvider {
 public:
  virtual ~ICatalogDetailsProvider() = default;
  virtual bool load(std::string_view project_id,
                    CatalogProjectDetails& output) = 0;
};

class CatalogRepository final : public ICatalogDetailsProvider {
 public:
  static constexpr std::size_t kMaxProjects = 128;
  static constexpr std::uint32_t kMaxImageBytes = 6U * 1024U * 1024U;
  static constexpr std::uint8_t kKnownBoardMask =
      CatalogBoardOspi | CatalogBoardQspi | CatalogBoardLilygoTEmbed;

  // Legacy summary-only replacement. It deliberately clears details so a
  // stale release manifest can never survive a summary-only refresh.
  void replace(std::vector<CatalogProjectSummary> summaries);
  // Transactional complete-document replacement. Invalid input leaves the
  // previous repository and generation untouched.
  bool replaceDocument(std::vector<CatalogProjectEntry> entries);
  static bool validateDocument(const std::vector<CatalogProjectEntry>& entries,
                               std::string* reason = nullptr);
  static bool validHttpsUrl(std::string_view value);
  static bool validSha256(std::string_view value);
  void clear();
  void sortFeaturedFirst();
  std::size_t indexOf(std::string_view project_id) const noexcept;

  std::size_t size() const noexcept { return summaries_.size(); }
  bool empty() const noexcept { return summaries_.empty(); }
  std::uint64_t generation() const noexcept { return generation_; }
  const CatalogProjectSummary* at(std::size_t index) const noexcept;
  const CatalogProjectSummary* find(std::string_view project_id) const noexcept;

  bool load(std::string_view project_id,
            CatalogProjectDetails& output) override;
  bool loadDetails(std::string_view project_id,
                   ICatalogDetailsProvider& provider,
                   CatalogProjectDetails& output) const;

 private:
  std::vector<CatalogProjectSummary> summaries_;
  std::vector<CatalogProjectDetails> details_;
  std::uint64_t generation_ = 0;
};

}  // namespace amir::boot_hub
