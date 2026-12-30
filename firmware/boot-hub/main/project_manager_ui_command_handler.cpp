#include "project_manager_ui_command_handler.hpp"

#include <utility>

namespace amir::boot_hub {

bool ProjectManagerUiCommandHandler::refreshView() {
  std::vector<InstalledProject> installed;
  std::vector<CatalogProjectEntry> catalog_entries;
  if (!manager_.installedProjects(installed) ||
      !manager_.catalogEntries(catalog_entries)) {
    controller_.reportCommandResult(
        {OperationCode::StorageUnavailable, "Project lists are unavailable."});
    return false;
  }

  std::vector<ProjectInfo> installed_rows;
  installed_rows.reserve(installed.size());
  for (const auto& item : installed) {
    ProjectInfo row;
    row.id = item.identity.id;
    row.name = item.identity.name;
    row.version = item.identity.version;
    row.board = board_;
    row.installed = true;
    row.image_size = item.image_size;
    row.status = "Installed";
    installed_rows.push_back(std::move(row));
  }

  // UiController evaluates the authoritative policy for each row. This keeps
  // launch visibility, auto-start and the eventual boot request on one policy
  // path instead of maintaining a second hard-coded UI eligibility rule.
  controller_.setInstalledProjects(std::move(installed_rows), availability_);
  controller_.setCatalogDocument(std::move(catalog_entries));
  StorageSnapshot storage{};
  const bool storage_available = manager_.storageSnapshot(storage);
  controller_.setStorageSnapshot(storage, storage_available);
  return true;
}

void ProjectManagerUiCommandHandler::handle(const UiCommand& command) {
  OperationResult result;
  switch (command.kind) {
    case CommandKind::Launch:
      result = manager_.launch(command.project_id);
      break;
    case CommandKind::SetDefault:
      result = manager_.setDefault(command.project_id);
      // setDefault returns success only after BootControlService has committed
      // the new journal record. Update the UI after that durable commit, never
      // optimistically and never from the registry's legacy flag.
      if (result.ok()) controller_.setDefaultProject(command.project_id);
      break;
    case CommandKind::Backup:
      result = manager_.createBackup(command.project_id);
      break;
    case CommandKind::Uninstall:
      result = manager_.uninstall(command.project_id);
      break;
    case CommandKind::Install:
      result = manager_.install(command.project_id);
      break;
    case CommandKind::Restore:
      result = manager_.restoreBackup(command.project_id);
      break;
    case CommandKind::Restart:
    case CommandKind::LowPowerShutdown:
    case CommandKind::ReturnToBootHub:
    case CommandKind::EmergencyRestart: {
      if (power_control_ == nullptr) {
        controller_.reportCommandUnavailable();
        return;
      }
      PowerAction action = PowerAction::Restart;
      if (command.kind == CommandKind::LowPowerShutdown) action = PowerAction::LowPowerShutdown;
      else if (command.kind == CommandKind::ReturnToBootHub) action = PowerAction::ReturnToBootHub;
      else if (command.kind == CommandKind::EmergencyRestart) action = PowerAction::EmergencyRestart;
      if (!power_control_->execute(action))
        controller_.reportCommandResult({OperationCode::StorageUnavailable, "Power action is unavailable on this board."});
      return;
    }
    case CommandKind::None:
      return;
  }
  refreshView();
  controller_.reportCommandResult(result);
}

}  // namespace amir::boot_hub
