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
    row.launchable = false;  // Fail closed until BootPolicy availability is wired.
    row.image_size = item.image_size;
    row.status = "Installed";
    installed_rows.push_back(std::move(row));
  }

  controller_.setInstalledProjects(std::move(installed_rows));
  // All catalog states remain visible. Only entries with a matching verified
  // board asset are marked installable by the decoder/provider. Details stay
  // in the bounded catalog repository rather than expanding every UI row.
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
    case CommandKind::None:
      return;
  }
  refreshView();
  controller_.reportCommandResult(result);
}

}  // namespace amir::boot_hub
