#pragma once

#include "boot_policy.hpp"
#include "project_services.hpp"
#include "catalog_repository.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace amir::boot_hub {

enum class BoardVariant { Ospi, Qspi, Unknown };
enum class Page {
  Home,
  Projects,
  ProjectDetail,
  Catalog,
  CatalogDetail,
  Storage,
  Wifi,
  BackupRestore,
  Settings,
  Recovery,
  Power,
  PowerConfirm,
  Confirm
};
enum class CommandKind { None, Launch, SetDefault, Backup, Uninstall, Install, Restore, Restart, LowPowerShutdown, ReturnToBootHub, EmergencyRestart, SetAutoShutdown };

struct ProjectInfo {
  std::string id;
  std::string name;
  std::string version;
  BoardVariant board = BoardVariant::Unknown;
  bool installed = false;
  bool launchable = false;
  bool installable = false;
  bool featured = false;
  std::uint32_t image_size = 0;
  std::uint32_t slot_capacity = 0;
  std::string status;
};

struct UiCommand {
  CommandKind kind = CommandKind::None;
  std::string project_id;
};

struct UiSnapshot {
  Page page = Page::Home;
  std::string title;
  std::vector<std::string> rows;
  std::size_t selected = 0;
  std::size_t first_row = 0;
  std::size_t total_rows = 0;
  std::string status;
  std::uint32_t countdown_ms = 0;
};

class UiController {
 public:
  explicit UiController(BoardVariant board);

  void setInstalledProjects(std::vector<ProjectInfo> projects);
  // Re-evaluates launchability through the same authority used by BootPolicy.
  // The supplied project list remains storage-neutral; the authority must
  // validate registry presence, board compatibility and executable metadata.
  void setInstalledProjects(std::vector<ProjectInfo> projects,
                            const IProjectAvailability& availability);
  void setCatalogProjects(std::vector<ProjectInfo> projects);
  void setCatalogDocument(std::vector<CatalogProjectEntry> entries);
  void setCatalogSummaries(std::vector<CatalogProjectSummary> summaries);
  void setDefaultProject(std::string project_id);
  void setStorageSnapshot(const StorageSnapshot& snapshot, bool available);
  void startAutoStartCountdown(std::string project_id, std::uint32_t duration_ms);
  void tick(std::uint32_t elapsed_ms);

  void rotate(int steps);
  void shortPress();
  void longPress();
  void cancelCountdown();

  UiSnapshot snapshot() const;
  bool consumeDirty();
  UiCommand takeCommand();
  void reportCommandUnavailable();
  void reportCommandResult(const OperationResult& result);
  Page page() const { return page_; }

 private:
  enum class DetailSource { Installed, Catalog };
  enum class DetailAction { Launch, SetDefault, Backup, Uninstall, Install, Back };

  BoardVariant board_;
  Page page_ = Page::Home;
  std::size_t selected_ = 0;
  std::vector<ProjectInfo> installed_;
  CatalogRepository catalog_;
  std::vector<std::string> home_rows_;
  std::vector<std::string> detail_rows_;
  std::string default_project_id_;
  StorageSnapshot storage_snapshot_{};
  bool storage_available_ = false;
  std::string countdown_project_id_;
  std::uint32_t countdown_ms_ = 0;
  std::string status_ = "Ready";
  std::size_t detail_index_ = 0;
  bool detail_valid_ = false;
  const ProjectInfo* detailInstalledProject() const;
  const CatalogProjectSummary* detailCatalogProject() const;
  const std::string& detailProjectName() const;
  DetailSource detail_source_ = DetailSource::Installed;
  std::optional<DetailAction> pending_action_;
  std::optional<DetailAction> confirm_action_;
  UiCommand command_;
  UiCommand pending_power_command_;
  bool dirty_ = true;

  void enterDetail(DetailSource source);
  void enterHomeRow();
  void enterConfirm(DetailAction action);
  void execute(DetailAction action);
  void goBack();
  void clampSelection();
  std::size_t rowCount() const;
  static bool destructive(DetailAction action);
};

}  // namespace amir::boot_hub
