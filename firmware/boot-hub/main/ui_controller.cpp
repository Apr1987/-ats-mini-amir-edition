#include "ui_controller.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace amir::boot_hub {
namespace {
constexpr const char* kHomeRows[] = {
    "Installed Projects", "Online Catalog", "Storage Manager", "Wi-Fi",
    "Backup & Restore", "Settings", "Recovery"};
}

UiController::UiController(BoardVariant board) : board_(board) {
  home_rows_.assign(std::begin(kHomeRows), std::end(kHomeRows));
}

void UiController::setInstalledProjects(std::vector<ProjectInfo> projects) {
  installed_.clear();
  for (auto& project : projects) {
    if (project.installed) installed_.push_back(std::move(project));
  }
  clampSelection();
}

void UiController::setCatalogProjects(std::vector<ProjectInfo> projects) {
  catalog_ = std::move(projects);
  std::stable_sort(catalog_.begin(), catalog_.end(),
                   [](const ProjectInfo& a, const ProjectInfo& b) {
                     return a.featured && !b.featured;
                   });
  clampSelection();
}

void UiController::setDefaultProject(std::string project_id) {
  default_project_id_ = std::move(project_id);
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
    return;
  }
  countdown_project_id_ = std::move(project_id);
  countdown_ms_ = duration_ms;
  status_ = "Auto-start scheduled";
}

void UiController::tick(std::uint32_t elapsed_ms) {
  if (countdown_ms_ == 0) return;
  if (elapsed_ms < countdown_ms_) {
    countdown_ms_ -= elapsed_ms;
    return;
  }
  const auto found = std::find_if(installed_.begin(), installed_.end(),
                                  [&](const ProjectInfo& p) {
                                    return p.id == countdown_project_id_ && p.launchable;
                                  });
  countdown_ms_ = 0;
  if (found == installed_.end()) {
    status_ = "Auto-start cancelled: project unavailable";
    countdown_project_id_.clear();
    return;
  }
  command_ = {CommandKind::Launch, found->id};
  status_ = "Launching " + found->name;
  countdown_project_id_.clear();
}

void UiController::cancelCountdown() {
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
}

void UiController::shortPress() {
  switch (page_) {
    case Page::Home:
      enterHomeRow();
      break;
    case Page::Projects:
      enterDetail(DetailSource::Installed);
      break;
    case Page::Catalog:
      enterDetail(DetailSource::Catalog);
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
    case Page::Wifi:
    case Page::BackupRestore:
    case Page::Settings:
    case Page::Recovery:
      status_ = "This section is not wired to device services yet";
      break;
  }
}

void UiController::longPress() {
  cancelCountdown();
  if (page_ == Page::Confirm) {
    confirm_action_.reset();
    goBack();
    status_ = "Cancelled";
    return;
  }
  goBack();
}

UiSnapshot UiController::snapshot() const {
  UiSnapshot result;
  snapshot(result);
  return result;
}

void UiController::snapshot(UiSnapshot& result) const {
  result.page = page_;
  result.selected = selected_;
  result.status = status_;
  result.countdown_ms = countdown_ms_;

  switch (page_) {
    case Page::Home:
      result.title = "AMIR BOOT HUB";
      result.rows.resize(home_rows_.size());
      for (std::size_t i = 0; i < home_rows_.size(); ++i)
        result.rows[i].assign(home_rows_[i]);
      break;
    case Page::Projects:
      result.title = "Installed Projects";
      result.rows.resize(installed_.size());
      for (std::size_t i = 0; i < installed_.size(); ++i) {
        const auto& project = installed_[i];
        auto& row = result.rows[i];
        row.assign(project.name);
        row.append("  ");
        row.append(project.status.empty() ? "Installed" : project.status);
      }
      break;
    case Page::Catalog:
      result.title = "Online Catalog";
      result.rows.resize(catalog_.size());
      for (std::size_t i = 0; i < catalog_.size(); ++i) {
        const auto& project = catalog_[i];
        auto& row = result.rows[i];
        row.assign(project.featured ? "* " : "");
        row.append(project.name);
        row.append(project.installable && project.board == board_ ? "  Ready" : "  Info");
      }
      break;
    case Page::ProjectDetail:
    case Page::CatalogDetail:
      result.title = detail_project_ ? detail_project_->name : "Project";
      result.rows.resize(detail_rows_.size());
      for (std::size_t i = 0; i < detail_rows_.size(); ++i)
        result.rows[i].assign(detail_rows_[i]);
      break;
    case Page::Storage: {
      static constexpr const char* rows[] = {"App Slots", "Cache", "Reserved Space", "Back"};
      result.title = "Storage Manager";
      result.rows.resize(std::size(rows));
      for (std::size_t i = 0; i < std::size(rows); ++i) result.rows[i].assign(rows[i]);
      break;
    }
    case Page::Wifi: {
      static constexpr const char* rows[] = {"Scan Networks", "Saved Networks", "Connection Status", "Back"};
      result.title = "Wi-Fi";
      result.rows.resize(std::size(rows));
      for (std::size_t i = 0; i < std::size(rows); ++i) result.rows[i].assign(rows[i]);
      break;
    }
    case Page::BackupRestore: {
      static constexpr const char* rows[] = {"Create Backup", "Restore Backup", "Back"};
      result.title = "Backup & Restore";
      result.rows.resize(std::size(rows));
      for (std::size_t i = 0; i < std::size(rows); ++i) result.rows[i].assign(rows[i]);
      break;
    }
    case Page::Settings: {
      static constexpr const char* rows[] = {"Auto-start", "Display", "Language", "About", "Back"};
      result.title = "Settings";
      result.rows.resize(std::size(rows));
      for (std::size_t i = 0; i < std::size(rows); ++i) result.rows[i].assign(rows[i]);
      break;
    }
    case Page::Recovery: {
      static constexpr const char* rows[] = {"Verify Projects", "Boot Metadata", "USB Recovery Help", "Back"};
      result.title = "Recovery";
      result.rows.resize(std::size(rows));
      for (std::size_t i = 0; i < std::size(rows); ++i) result.rows[i].assign(rows[i]);
      break;
    }
    case Page::Confirm: {
      static constexpr const char* rows[] = {"Confirm", "Cancel"};
      result.title = "Confirm Action";
      result.rows.resize(std::size(rows));
      for (std::size_t i = 0; i < std::size(rows); ++i) result.rows[i].assign(rows[i]);
      break;
    }
  }
  if (!result.rows.empty() && result.selected >= result.rows.size())
    result.selected = result.rows.size() - 1;
}

UiCommand UiController::takeCommand() {
  UiCommand result = command_;
  command_ = {};
  return result;
}

const std::vector<ProjectInfo>& UiController::activeList() const {
  return detail_source_ == DetailSource::Installed ? installed_ : catalog_;
}

std::vector<ProjectInfo>& UiController::activeList() {
  return detail_source_ == DetailSource::Installed ? installed_ : catalog_;
}

const ProjectInfo* UiController::selectedProject() const {
  const auto& list = activeList();
  return selected_ < list.size() ? &list[selected_] : nullptr;
}

void UiController::enterDetail(DetailSource source) {
  detail_source_ = source;
  const auto& list = activeList();
  if (selected_ >= list.size()) {
    status_ = "No project selected";
    return;
  }
  detail_project_ = list[selected_];
  detail_rows_.clear();
  if (source == DetailSource::Installed) {
    if (detail_project_->launchable) detail_rows_.push_back("Launch");
    detail_rows_.push_back("Set as Default");
    detail_rows_.push_back("Backup");
    detail_rows_.push_back("Uninstall");
    page_ = Page::ProjectDetail;
  } else {
    if (detail_project_->installable && detail_project_->board == board_)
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
  if (!detail_project_) return;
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
  command_ = {kind, detail_project_->id};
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
      page_ = Page::Home;
      selected_ = 0;
      break;
    case Page::ProjectDetail: page_ = Page::Projects; selected_ = 0; break;
    case Page::CatalogDetail: page_ = Page::Catalog; selected_ = 0; break;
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
    case Page::Projects: return installed_.size();
    case Page::Catalog: return catalog_.size();
    case Page::ProjectDetail:
    case Page::CatalogDetail: return detail_rows_.size();
    case Page::Storage: return 4;
    case Page::Wifi: return 4;
    case Page::BackupRestore: return 3;
    case Page::Settings: return 5;
    case Page::Recovery: return 4;
    case Page::Confirm: return 2;
  }
  return 0;
}

bool UiController::destructive(DetailAction action) {
  return action == DetailAction::Install || action == DetailAction::Uninstall;
}

}  // namespace amir::boot_hub
