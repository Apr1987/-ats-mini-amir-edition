#include "ui_controller.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace amir::boot_hub {
namespace {
std::string formatBytes(std::uint64_t bytes) {
  constexpr std::uint64_t kKiB = 1024U;
  constexpr std::uint64_t kMiB = 1024U * 1024U;
  if (bytes >= kMiB) {
    const auto tenths = (bytes * 10U) / kMiB;
    return std::to_string(tenths / 10U) + "." +
           std::to_string(tenths % 10U) + " MiB";
  }
  if (bytes >= kKiB) {
    const auto tenths = (bytes * 10U) / kKiB;
    return std::to_string(tenths / 10U) + "." +
           std::to_string(tenths % 10U) + " KiB";
  }
  return std::to_string(bytes) + " B";
}

constexpr const char* kHomeRows[] = {
    "Installed Projects", "Online Catalog", "Storage Manager", "Wi-Fi",
    "Backup & Restore", "Settings", "Recovery", "Power & Restart"};
}

UiController::UiController(BoardVariant board) : board_(board) {
  home_rows_.assign(std::begin(kHomeRows), std::end(kHomeRows));
}

void UiController::setInstalledProjects(
    std::vector<ProjectInfo> projects,
    const IProjectAvailability& availability) {
  for (auto& project : projects) {
    project.launchable =
        project.installed && availability.isLaunchable(project.id);
  }
  setInstalledProjects(std::move(projects));
}

void UiController::setInstalledProjects(std::vector<ProjectInfo> projects) {
  const bool list_active = page_ == Page::Projects;
  const bool detail_active =
      (page_ == Page::ProjectDetail || page_ == Page::Confirm) &&
      detail_source_ == DetailSource::Installed && detail_valid_;
  std::string selected_id;
  if (list_active && selected_ < installed_.size())
    selected_id = installed_[selected_].id;
  else if (detail_active && detail_index_ < installed_.size())
    selected_id = installed_[detail_index_].id;

  if (detail_source_ == DetailSource::Installed) {
    detail_valid_ = false;
    confirm_action_.reset();
    pending_action_.reset();
    if (page_ == Page::ProjectDetail || page_ == Page::Confirm) page_ = Page::Projects;
  }
  installed_.clear();
  installed_.reserve(projects.size());
  for (auto& project : projects) {
    if (project.installed) installed_.push_back(std::move(project));
  }
  if (list_active || detail_active) {
    const auto found = std::find_if(installed_.begin(), installed_.end(),
                                    [&](const ProjectInfo& p) {
                                      return p.id == selected_id;
                                    });
    if (!selected_id.empty() && found != installed_.end())
      selected_ = static_cast<std::size_t>(found - installed_.begin());
    else
      clampSelection();
  }
  dirty_ = true;
}

void UiController::setCatalogProjects(std::vector<ProjectInfo> projects) {
  std::vector<CatalogProjectSummary> summaries;
  summaries.reserve(projects.size());
  for (auto& project : projects) {
    CatalogProjectSummary summary;
    summary.id = std::move(project.id);
    summary.name = std::move(project.name);
    summary.version = std::move(project.version);
    summary.image_size = project.image_size;
    summary.slot_capacity = project.slot_capacity;
    summary.board_mask = project.board == BoardVariant::Ospi
                             ? CatalogBoardOspi
                             : (project.board == BoardVariant::Qspi
                                    ? CatalogBoardQspi
                                    : CatalogBoardNone);
    summary.featured = project.featured;
    summary.installable = project.installable;
    summaries.push_back(std::move(summary));
  }
  setCatalogSummaries(std::move(summaries));
}

void UiController::setCatalogDocument(
    std::vector<CatalogProjectEntry> entries) {
  const bool list_active = page_ == Page::Catalog;
  const bool detail_active =
      (page_ == Page::CatalogDetail || page_ == Page::Confirm) &&
      detail_source_ == DetailSource::Catalog && detail_valid_;
  std::string selected_id;
  if (list_active) {
    const auto* selected = catalog_.at(selected_);
    if (selected != nullptr) selected_id = selected->id;
  } else if (detail_active) {
    const auto* selected = catalog_.at(detail_index_);
    if (selected != nullptr) selected_id = selected->id;
  }

  if (!catalog_.replaceDocument(std::move(entries))) {
    status_ = "Catalog metadata rejected";
    dirty_ = true;
    return;
  }
  if (detail_source_ == DetailSource::Catalog) {
    detail_valid_ = false;
    confirm_action_.reset();
    pending_action_.reset();
    if (page_ == Page::CatalogDetail || page_ == Page::Confirm)
      page_ = Page::Catalog;
  }
  if (list_active || detail_active) {
    const auto found = catalog_.indexOf(selected_id);
    if (!selected_id.empty() && found != static_cast<std::size_t>(-1))
      selected_ = found;
    else
      clampSelection();
  }
  dirty_ = true;
}

void UiController::setCatalogSummaries(
    std::vector<CatalogProjectSummary> summaries) {
  const bool list_active = page_ == Page::Catalog;
  const bool detail_active =
      (page_ == Page::CatalogDetail || page_ == Page::Confirm) &&
      detail_source_ == DetailSource::Catalog && detail_valid_;
  std::string selected_id;
  if (list_active) {
    const auto* selected = catalog_.at(selected_);
    if (selected != nullptr) selected_id = selected->id;
  } else if (detail_active) {
    const auto* selected = catalog_.at(detail_index_);
    if (selected != nullptr) selected_id = selected->id;
  }

  if (detail_source_ == DetailSource::Catalog) {
    detail_valid_ = false;
    confirm_action_.reset();
    pending_action_.reset();
    if (page_ == Page::CatalogDetail || page_ == Page::Confirm)
      page_ = Page::Catalog;
  }

  catalog_.replace(std::move(summaries));
  catalog_.sortFeaturedFirst();
  if (list_active || detail_active) {
    const auto found = catalog_.indexOf(selected_id);
    if (!selected_id.empty() && found != static_cast<std::size_t>(-1))
      selected_ = found;
    else
      clampSelection();
  }
  dirty_ = true;
}

void UiController::setDefaultProject(std::string project_id) {
  default_project_id_ = std::move(project_id);
  dirty_ = true;
}

void UiController::setStorageSnapshot(const StorageSnapshot& snapshot,
                                      bool available) {
  storage_snapshot_ = snapshot;
  storage_available_ = available;
  if (page_ == Page::Storage) dirty_ = true;
}

void UiController::startAutoStartCountdown(std::string project_id,
                                           std::uint32_t duration_ms) {
  const auto found = std::find_if(installed_.begin(), installed_.end(),
                                  [&](const ProjectInfo& p) {
                                    return p.id == project_id && p.launchable;
                                  });
  if (found == installed_.end() || duration_ms == 0) {
    cancelCountdown();
    status_ = "Auto-start unavailable";
    dirty_ = true;
    return;
  }
  countdown_project_id_ = std::move(project_id);
  countdown_ms_ = duration_ms;
  status_ = "Auto-start scheduled";
  dirty_ = true;
}

void UiController::tick(std::uint32_t elapsed_ms) {
  if (countdown_ms_ == 0) return;
  const auto old_display_seconds = (countdown_ms_ - 1U) / 1000U + 1U;
  if (elapsed_ms < countdown_ms_) {
    countdown_ms_ -= elapsed_ms;
    const auto new_display_seconds = (countdown_ms_ - 1U) / 1000U + 1U;
    if (new_display_seconds != old_display_seconds) dirty_ = true;
    return;
  }
  const auto found = std::find_if(installed_.begin(), installed_.end(),
                                  [&](const ProjectInfo& p) {
                                    return p.id == countdown_project_id_ && p.launchable;
                                  });
  countdown_ms_ = 0;
  dirty_ = true;
  if (found == installed_.end()) {
    status_ = "Auto-start cancelled: project unavailable";
    countdown_project_id_.clear();
    return;
  }
  command_ = {CommandKind::Launch, found->id};
  status_ = "Launch request queued: " + found->name;
  countdown_project_id_.clear();
}

void UiController::cancelCountdown() {
  if (countdown_ms_ != 0 || !countdown_project_id_.empty()) dirty_ = true;
  countdown_ms_ = 0;
  countdown_project_id_.clear();
}

void UiController::rotate(int steps) {
  if (steps == 0) return;
  cancelCountdown();
  const auto rows = rowCount();
  if (rows == 0) return;
  const auto count = static_cast<long long>(rows);
  long long next = (static_cast<long long>(selected_) + steps) % count;
  if (next < 0) next += count;
  selected_ = static_cast<std::size_t>(next);
  dirty_ = true;
}

void UiController::shortPress() {
  dirty_ = true;
  switch (page_) {
    case Page::Home:
      enterHomeRow();
      break;
    case Page::Projects:
      if (installed_.empty()) status_ = "No projects installed";
      else enterDetail(DetailSource::Installed);
      break;
    case Page::Catalog:
      if (catalog_.size() == 0) {
        if (selected_ == 1) {
          page_ = Page::Wifi;
          selected_ = 0;
          status_ = "Opening Wi-Fi manager";
        } else {
          status_ = "Catalog unavailable";
        }
      } else {
        enterDetail(DetailSource::Catalog);
      }
      break;
    case Page::ProjectDetail:
    case Page::CatalogDetail:
      if (selected_ >= detail_rows_.size()) return;
      if (detail_rows_[selected_] == "Launch") execute(DetailAction::Launch);
      else if (detail_rows_[selected_] == "Set as Default") execute(DetailAction::SetDefault);
      else if (detail_rows_[selected_] == "Backup") execute(DetailAction::Backup);
      else if (detail_rows_[selected_] == "Uninstall") enterConfirm(DetailAction::Uninstall);
      else if (detail_rows_[selected_] == "Install") enterConfirm(DetailAction::Install);
      else goBack();
      break;
    case Page::PowerConfirm:
      if (selected_ == 0) {
        command_ = pending_power_command_;
        pending_power_command_ = {};
        page_ = Page::Power;
        status_ = "Power action confirmed";
      } else {
        pending_power_command_ = {};
        page_ = Page::Power;
        status_ = "Power action cancelled";
      }
      selected_ = 0;
      break;
    case Page::Confirm:
      if (selected_ == 0 && confirm_action_) execute(*confirm_action_);
      else {
        confirm_action_.reset();
        pending_action_.reset();
        goBack();
        status_ = "Cancelled";
      }
      break;
    case Page::Storage:
      if ((!storage_available_ && selected_ == 2) ||
          (storage_available_ && selected_ == 7)) {
        goBack();
      } else {
        status_ = storage_available_
                      ? "Storage details are read-only"
                      : "Project storage is unavailable";
      }
      break;
    case Page::Wifi:
      status_ = "Opening Wi-Fi manager";
      break;
    case Page::BackupRestore:
      if (selected_ == 2) goBack();
      else status_ = selected_ == 0
                         ? "Use host USB client for project-image backup; not full-flash"
                         : "Use host USB client for signed-catalog project restore";
      break;
    case Page::Settings:
      if (selected_ == 4) goBack();
      else if (selected_ == 3) status_ = "AMIR BOOT HUB";
      else status_ = "Setting service is not connected yet";
      break;
    case Page::Recovery:
      if (selected_ == 3) goBack();
      else status_ = "Recovery service is not connected yet";
      break;
    case Page::Power:
      if (selected_ == 8) { goBack(); break; }
      if (selected_ == 2) {
        page_ = Page::Home;
        selected_ = 0;
        status_ = "Returned to BOOT HUB home";
        break;
      }
      if (selected_ >= 4 && selected_ <= 7) {
        static constexpr const char* seconds[] = {"0", "300", "900", "1800"};
        command_ = {CommandKind::SetAutoShutdown, seconds[selected_ - 4]};
        status_ = "Auto shutdown setting requested";
        break;
      }
      command_ = {selected_ == 0 ? CommandKind::Restart : selected_ == 1 ? CommandKind::LowPowerShutdown : CommandKind::EmergencyRestart, {}};
      pending_power_command_ = command_;
      command_ = {};
      page_ = Page::PowerConfirm;
      selected_ = 0;
      status_ = "Confirm power action";
      break;
  }
}

void UiController::longPress() {
  dirty_ = true;
  cancelCountdown();
  if (page_ == Page::Confirm) {
    confirm_action_.reset();
    goBack();
    status_ = "Cancelled";
    return;
  }
  if (page_ == Page::PowerConfirm) {
    pending_power_command_ = {};
    goBack();
    status_ = "Power action cancelled";
    return;
  }
  goBack();
}

UiSnapshot UiController::snapshot() const {
  UiSnapshot result;
  result.page = page_;
  result.selected = selected_;
  result.status = status_;
  result.countdown_ms = countdown_ms_;
  result.total_rows = rowCount();
  switch (page_) {
    case Page::Home:
      result.title = "AMIR BOOT HUB";
      result.rows = home_rows_;
      break;
    case Page::Projects: {
      result.title = "Installed Projects";
      if (installed_.empty()) {
        result.rows = {"No projects installed"};
        break;
      }
      constexpr std::size_t kPageRows = 5;
      result.first_row = selected_ >= kPageRows ? selected_ - kPageRows + 1 : 0;
      const auto end = std::min(installed_.size(), result.first_row + kPageRows);
      result.rows.reserve(end - result.first_row);
      for (std::size_t i = result.first_row; i < end; ++i) {
        const auto& project = installed_[i];
        std::string row = project.name;
        if (!default_project_id_.empty() && project.id == default_project_id_)
          row += "  [Default]";
        row += "  " + (project.status.empty() ? "Installed" : project.status);
        result.rows.push_back(std::move(row));
      }
      break;
    }
    case Page::Catalog: {
      result.title = "Online Catalog";
      if (catalog_.size() == 0) {
        result.rows = {"Catalog unavailable", "Connect Wi-Fi to retry"};
        break;
      }
      constexpr std::size_t kPageRows = 5;
      result.first_row = selected_ >= kPageRows ? selected_ - kPageRows + 1 : 0;
      const auto end = std::min(catalog_.size(), result.first_row + kPageRows);
      result.rows.reserve(end - result.first_row);
      const std::uint8_t board_bit = board_ == BoardVariant::Ospi
                                         ? CatalogBoardOspi
                                         : (board_ == BoardVariant::Qspi
                                                ? CatalogBoardQspi
                                                : CatalogBoardNone);
      for (std::size_t i = result.first_row; i < end; ++i) {
        const auto* project = catalog_.at(i);
        if (project == nullptr) continue;
        std::string row = project->featured ? "* " : "";
        row += project->name;
        if (project->installable && (project->board_mask & board_bit) != 0)
          row += "  Ready";
        else if (project->usb_only)
          row += "  USB";
        else
          row += "  Info";
        result.rows.push_back(std::move(row));
      }
      break;
    }
    case Page::ProjectDetail:
    case Page::CatalogDetail:
      result.title = detailProjectName();
      result.rows = detail_rows_;
      break;
    case Page::Storage:
      result.title = "Storage Manager";
      if (!storage_available_) {
        result.rows = {"Project pool unavailable", "No storage data", "Back"};
      } else {
        result.rows = {
            "Pool: Ready",
            "Capacity: " + formatBytes(storage_snapshot_.total_bytes),
            "Reserved: " + formatBytes(storage_snapshot_.reserved_bytes),
            "Used: " + formatBytes(storage_snapshot_.used_bytes),
            "Free: " + formatBytes(storage_snapshot_.free_bytes),
            "Largest free: " + formatBytes(storage_snapshot_.largest_free_extent),
            "Projects: " + std::to_string(storage_snapshot_.installed_project_count),
            "Back"};
      }
      break;
    case Page::Wifi: result.title = "Wi-Fi"; result.rows = {"Scan Networks", "Saved Networks", "Connection Status", "Back"}; break;
    case Page::BackupRestore: result.title = "Backup & Restore"; result.rows = {"Backup via USB Host", "Restore via USB Host", "Back"}; break;
    case Page::Settings: result.title = "Settings"; result.rows = {"Auto-start", "Display", "Language", "About", "Back"}; break;
    case Page::Recovery: result.title = "Recovery"; result.rows = {"Verify Projects", "Boot Metadata", "USB Recovery Help", "Back"}; break;
    case Page::Power: result.title = "Power & Restart"; result.rows = {"Restart Radio", "Low-Power Shutdown", "Return to BOOT HUB", "Emergency Restart", "Auto Shutdown: Off", "Auto Shutdown: 5 min", "Auto Shutdown: 15 min", "Auto Shutdown: 30 min", "Back"}; break;
    case Page::PowerConfirm: result.title = "Confirm Power Action"; result.rows = {"Confirm", "Cancel"}; break;
    case Page::Confirm: result.title = "Confirm Action"; result.rows = {"Confirm", "Cancel"}; break;
  }
  if (page_ != Page::Projects && page_ != Page::Catalog &&
      !result.rows.empty() && result.selected >= result.rows.size())
    result.selected = result.rows.size() - 1;
  return result;
}

bool UiController::consumeDirty() {
  const bool was_dirty = dirty_;
  dirty_ = false;
  return was_dirty;
}

UiCommand UiController::takeCommand() {
  UiCommand result = command_;
  command_ = {};
  return result;
}

void UiController::reportCommandUnavailable() {
  status_ = "Action unavailable: boot services are not connected";
  dirty_ = true;
}

void UiController::reportCommandResult(const OperationResult& result) {
  status_ = result.message.empty()
                ? (result.ok() ? "Operation completed." : "Operation failed.")
                : result.message;
  dirty_ = true;
}

const ProjectInfo* UiController::detailInstalledProject() const {
  return detail_valid_ && detail_source_ == DetailSource::Installed &&
                 detail_index_ < installed_.size()
             ? &installed_[detail_index_]
             : nullptr;
}

const CatalogProjectSummary* UiController::detailCatalogProject() const {
  return detail_valid_ && detail_source_ == DetailSource::Catalog
             ? catalog_.at(detail_index_)
             : nullptr;
}

const std::string& UiController::detailProjectName() const {
  static const std::string empty = "Project";
  if (const auto* installed = detailInstalledProject()) return installed->name;
  if (const auto* catalog = detailCatalogProject()) return catalog->name;
  return empty;
}

void UiController::enterDetail(DetailSource source) {
  detail_source_ = source;
  const auto* installed_project =
      source == DetailSource::Installed && selected_ < installed_.size()
          ? &installed_[selected_]
          : nullptr;
  const auto* catalog_project =
      source == DetailSource::Catalog ? catalog_.at(selected_) : nullptr;
  if (installed_project == nullptr && catalog_project == nullptr) {
    status_ = "No project selected";
    return;
  }
  detail_index_ = selected_;
  detail_valid_ = true;
  const bool project_launchable =
      installed_project != nullptr && installed_project->launchable;
  const bool project_installable =
      catalog_project != nullptr && catalog_project->installable &&
      (catalog_project->board_mask &
       (board_ == BoardVariant::Ospi
            ? CatalogBoardOspi
            : (board_ == BoardVariant::Qspi ? CatalogBoardQspi
                                            : CatalogBoardNone))) != 0;
  detail_rows_.clear();
  if (source == DetailSource::Installed) {
    if (project_launchable) detail_rows_.push_back("Launch");
    detail_rows_.push_back("Set as Default");
    detail_rows_.push_back("Backup");
    detail_rows_.push_back("Uninstall");
    page_ = Page::ProjectDetail;
  } else {
    CatalogProjectDetails details;
    if (catalog_project != nullptr &&
        catalog_.load(catalog_project->id, details)) {
      status_ = "v" + catalog_project->version;
      if (!details.maintainer.empty()) status_ += " | " + details.maintainer;
      if (!details.description.empty()) {
        constexpr std::size_t kStatusDescriptionLimit = 56;
        status_ += " | " + details.description.substr(0, kStatusDescriptionLimit);
      }
    }
    if (project_installable)
      detail_rows_.push_back("Install");
    detail_rows_.push_back("Back");
    page_ = Page::CatalogDetail;
  }
  selected_ = 0;
}

void UiController::enterHomeRow() {
  if (selected_ >= home_rows_.size()) return;
  switch (selected_) {
    case 0: page_ = Page::Projects; break;
    case 1: page_ = Page::Catalog; break;
    case 2: page_ = Page::Storage; break;
    case 3: page_ = Page::Wifi; break;
    case 4: page_ = Page::BackupRestore; break;
    case 5: page_ = Page::Settings; break;
    case 6: page_ = Page::Recovery; break;
    case 7: page_ = Page::Power; break;
    default: return;
  }
  selected_ = 0;
}

void UiController::enterConfirm(DetailAction action) {
  confirm_action_ = action;
  pending_action_ = action;
  page_ = Page::Confirm;
  selected_ = 0;
  status_ = action == DetailAction::Uninstall ? "Remove this project and its slot?" : "Install this project?";
}

void UiController::execute(DetailAction action) {
  const auto* installed_project = detailInstalledProject();
  const auto* catalog_project = detailCatalogProject();
  if (installed_project == nullptr && catalog_project == nullptr) return;
  const std::string& project_id = installed_project != nullptr
                                      ? installed_project->id
                                      : catalog_project->id;
  if (action == DetailAction::Uninstall || action == DetailAction::Install) {
    // Confirmation page is the only route to destructive commands.
    if (!confirm_action_ || *confirm_action_ != action) return;
  }
  CommandKind kind = CommandKind::None;
  switch (action) {
    case DetailAction::Launch: kind = CommandKind::Launch; break;
    case DetailAction::SetDefault: kind = CommandKind::SetDefault; break;
    case DetailAction::Backup: kind = CommandKind::Backup; break;
    case DetailAction::Uninstall: kind = CommandKind::Uninstall; break;
    case DetailAction::Install: kind = CommandKind::Install; break;
    case DetailAction::Back: goBack(); return;
  }
  command_ = {kind, project_id};
  confirm_action_.reset();
  pending_action_.reset();
  page_ = detail_source_ == DetailSource::Installed ? Page::ProjectDetail : Page::CatalogDetail;
  status_ = "Request queued";
  selected_ = 0;
}

void UiController::goBack() {
  switch (page_) {
    case Page::Home: break;
    case Page::Projects:
    case Page::Catalog:
    case Page::Storage:
    case Page::Wifi:
    case Page::BackupRestore:
    case Page::Settings:
    case Page::Recovery:
    case Page::Power:
      page_ = Page::Home;
      selected_ = 0;
      break;
    case Page::ProjectDetail:
      page_ = Page::Projects;
      selected_ = detail_index_;
      clampSelection();
      break;
    case Page::CatalogDetail:
      page_ = Page::Catalog;
      selected_ = detail_index_;
      clampSelection();
      break;
    case Page::PowerConfirm:
      page_ = Page::Power;
      selected_ = 0;
      break;
    case Page::Confirm:
      page_ = detail_source_ == DetailSource::Installed ? Page::ProjectDetail : Page::CatalogDetail;
      selected_ = 0;
      break;
  }
}

void UiController::clampSelection() {
  const auto rows = rowCount();
  if (rows == 0) selected_ = 0;
  else if (selected_ >= rows) selected_ = rows - 1;
}

std::size_t UiController::rowCount() const {
  switch (page_) {
    case Page::Home: return home_rows_.size();
    case Page::Projects: return installed_.empty() ? 1 : installed_.size();
    case Page::Catalog: return catalog_.size() == 0 ? 2 : catalog_.size();
    case Page::ProjectDetail:
    case Page::CatalogDetail: return detail_rows_.size();
    case Page::Storage: return storage_available_ ? 8 : 3;
    case Page::Wifi: return 4;
    case Page::BackupRestore: return 3;
    case Page::Settings: return 5;
    case Page::Recovery: return 4;
    case Page::Power: return 9;
    case Page::PowerConfirm: return 2;
    case Page::Confirm: return 2;
  }
  return 0;
}

bool UiController::destructive(DetailAction action) {
  return action == DetailAction::Install || action == DetailAction::Uninstall;
}

}  // namespace amir::boot_hub
