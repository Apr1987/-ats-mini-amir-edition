#pragma once

#include "project_services.hpp"

namespace amir::boot_hub {

// Application-layer facade. It coordinates use cases but delegates all I/O to
// ports, so the same behavior can be host-tested without an ESP32 or flash.
class ProjectManager {
 public:
  ProjectManager(IProjectRepository& projects, ICatalogProvider& catalog,
                 IProjectInstaller& installer, IProjectExecution& execution,
                 IProjectBackup& backup, IStorageInspector& storage);

  OperationResult refreshCatalog();
  bool installedProjects(std::vector<InstalledProject>& output) const;
  bool catalogProjects(std::vector<PackageManifest>& output) const;
  bool catalogEntries(std::vector<CatalogProjectEntry>& output) const;
  bool catalogDetails(std::string_view project_id,
                      CatalogProjectDetails& output) const;
  bool storageSnapshot(StorageSnapshot& output) const;

  OperationResult install(std::string_view project_id);
  OperationResult update(std::string_view project_id);
  OperationResult uninstall(std::string_view project_id);
  OperationResult launch(std::string_view project_id);
  OperationResult setDefault(std::string_view project_id);
  OperationResult createBackup(std::string_view project_id);
  OperationResult restoreBackup(std::string_view backup_id);

 private:
  bool isInstalled(std::string_view project_id) const;

  IProjectRepository& projects_;
  ICatalogProvider& catalog_;
  IProjectInstaller& installer_;
  IProjectExecution& execution_;
  IProjectBackup& backup_;
  IStorageInspector& storage_;
};

}  // namespace amir::boot_hub
