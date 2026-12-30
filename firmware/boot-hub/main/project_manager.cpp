#include "project_manager.hpp"

namespace amir::boot_hub {
namespace {

OperationResult result(OperationCode code, const char* message) {
  return {code, message};
}

}  // namespace

ProjectManager::ProjectManager(IProjectRepository& projects,
                               ICatalogProvider& catalog,
                               IProjectInstaller& installer,
                               IProjectExecution& execution,
                               IProjectBackup& backup,
                               IStorageInspector& storage)
    : projects_(projects),
      catalog_(catalog),
      installer_(installer),
      execution_(execution),
      backup_(backup),
      storage_(storage) {}

OperationResult ProjectManager::refreshCatalog() {
  return catalog_.refresh();
}

bool ProjectManager::installedProjects(
    std::vector<InstalledProject>& output) const {
  output.clear();
  return projects_.list(output);
}

bool ProjectManager::catalogProjects(
    std::vector<PackageManifest>& output) const {
  output.clear();
  return catalog_.list(output);
}

bool ProjectManager::catalogEntries(
    std::vector<CatalogProjectEntry>& output) const {
  output.clear();
  return catalog_.listEntries(output);
}

bool ProjectManager::catalogDetails(std::string_view project_id,
                                    CatalogProjectDetails& output) const {
  output = {};
  return catalog_.loadDetails(project_id, output);
}

bool ProjectManager::storageSnapshot(StorageSnapshot& output) const {
  output = {};
  return storage_.snapshot(output);
}

bool ProjectManager::isInstalled(std::string_view project_id) const {
  if (project_id.empty()) return false;
  InstalledProject project;
  return projects_.find(project_id, project);
}

OperationResult ProjectManager::install(std::string_view project_id) {
  if (project_id.empty())
    return result(OperationCode::InvalidPackage, "Project ID is empty.");
  if (isInstalled(project_id))
    return result(OperationCode::AlreadyExists, "Project is already installed.");

  PackageManifest package;
  if (!catalog_.find(project_id, package))
    return result(OperationCode::NotFound, "Project is not present in the catalogue.");
  return installer_.install(package);
}

OperationResult ProjectManager::update(std::string_view project_id) {
  if (!isInstalled(project_id))
    return result(OperationCode::NotFound, "Installed project was not found.");

  PackageManifest package;
  if (!catalog_.find(project_id, package))
    return result(OperationCode::NotFound, "No catalogue release was found.");
  return installer_.update(package);
}

OperationResult ProjectManager::uninstall(std::string_view project_id) {
  if (!isInstalled(project_id))
    return result(OperationCode::NotFound, "Installed project was not found.");
  return installer_.uninstall(project_id);
}

OperationResult ProjectManager::launch(std::string_view project_id) {
  if (!isInstalled(project_id))
    return result(OperationCode::NotFound, "Installed project was not found.");
  return execution_.launch(project_id);
}

OperationResult ProjectManager::setDefault(std::string_view project_id) {
  if (!isInstalled(project_id))
    return result(OperationCode::NotFound, "Installed project was not found.");
  return execution_.setDefault(project_id);
}

OperationResult ProjectManager::createBackup(std::string_view project_id) {
  if (!isInstalled(project_id))
    return result(OperationCode::NotFound, "Installed project was not found.");
  return backup_.create(project_id);
}

OperationResult ProjectManager::restoreBackup(std::string_view backup_id) {
  if (backup_id.empty())
    return result(OperationCode::InvalidPackage, "Backup ID is empty.");
  return backup_.restore(backup_id);
}

}  // namespace amir::boot_hub
