#include "project_manager_ui_command_handler.hpp"

#include "catalog_repository.hpp"

#include <utility>

namespace amir::boot_hub {

bool ProjectManagerUiCommandHandler::refreshView() {
  std::vector<InstalledProject> installed;
  std::vector<PackageManifest> catalog;
  if (!manager_.installedProjects(installed) ||
      !manager_.catalogProjects(catalog)) {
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

  std::vector<ProjectInfo> catalog_rows;
  catalog_rows.reserve(catalog.size());
  for (const auto& item : catalog) {
    ProjectInfo row;
    row.id = item.identity.id;
    row.name = item.identity.name;
    row.version = item.identity.version;
    row.board = board_;
    row.installable = item.compatible_board_mask != 0 &&
                      ((item.compatible_board_mask &
                        (board_ == BoardVariant::Ospi
                             ? CatalogBoardOspi
                             : (board_ == BoardVariant::Qspi
                                    ? CatalogBoardQspi
                                    : CatalogBoardNone))) != 0);
    row.image_size = item.image_size;
    row.status = row.installable ? "Available" : "Incompatible";
    catalog_rows.push_back(std::move(row));
  }

  controller_.setInstalledProjects(std::move(installed_rows));
  controller_.setCatalogProjects(std::move(catalog_rows));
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
