#include "project_manager_ui_command_handler.hpp"

#include "catalog_repository.hpp"

#include <utility>

namespace {
bool validSha256(const std::string& value) {
  if (value.size() != 64U) return false;
  for (const unsigned char c : value) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

bool validPackageUri(const std::string& value) {
  return value.rfind("https://", 0) == 0;
}
}  // namespace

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
    const std::uint8_t board_mask =
        board_ == BoardVariant::Ospi ? CatalogBoardOspi :
        (board_ == BoardVariant::Qspi ? CatalogBoardQspi : CatalogBoardNone);
    row.installable = board_mask != CatalogBoardNone &&
                      item.compatible_board_mask != 0 &&
                      (item.compatible_board_mask & board_mask) != 0 &&
                      item.image_size > 0 && validSha256(item.image_sha256) &&
                      validPackageUri(item.package_uri);
    row.image_size = item.image_size;
    if (!manager_.catalogDetails(item.identity.id, row.catalog_details))
      continue;
    row.status = row.installable ? "Ready to install" :
                 ((item.compatible_board_mask & board_mask) == 0
                      ? "Incompatible" : "Release metadata incomplete");
    catalog_rows.push_back(std::move(row));
  }

  controller_.setInstalledProjects(std::move(installed_rows));
  // BootControlService's journal is the only authority for preferred project.
  // Registry is installation metadata and its legacy is_default flag is ignored.
  controller_.setCatalogProjects(std::move(catalog_rows));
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
