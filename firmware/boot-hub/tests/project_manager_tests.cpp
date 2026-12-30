#include "project_manager.hpp"

#include <cassert>
#include <iostream>
#include <utility>

using namespace amir::boot_hub;

namespace {

class Projects final : public IProjectRepository {
 public:
  bool list(std::vector<InstalledProject>& output) const override {
    output = records;
    return true;
  }
  bool find(std::string_view id, InstalledProject& output) const override {
    for (const auto& item : records) {
      if (item.identity.id == id) { output = item; return true; }
    }
    return false;
  }
  std::vector<InstalledProject> records;
};

class Catalog final : public ICatalogProvider {
 public:
  OperationResult refresh() override { ++refreshes; return {OperationCode::Ok, "refreshed"}; }
  bool list(std::vector<PackageManifest>& output) const override { output = packages; return true; }
  bool find(std::string_view id, PackageManifest& output) const override {
    for (const auto& item : packages) {
      if (item.identity.id == id) { output = item; return true; }
    }
    return false;
  }
  std::vector<PackageManifest> packages;
  unsigned refreshes = 0;
};

class Installer final : public IProjectInstaller {
 public:
  OperationResult install(const PackageManifest&) override { ++installs; return {OperationCode::Ok, "installed"}; }
  OperationResult update(const PackageManifest&) override { ++updates; return {OperationCode::Ok, "updated"}; }
  OperationResult uninstall(std::string_view) override { ++uninstalls; return {OperationCode::Ok, "removed"}; }
  unsigned installs = 0, updates = 0, uninstalls = 0;
};

class Execution final : public IProjectExecution {
 public:
  OperationResult launch(std::string_view) override { ++launches; return {OperationCode::Ok, "launched"}; }
  OperationResult setDefault(std::string_view) override { ++defaults; return {OperationCode::Ok, "default"}; }
  unsigned launches = 0, defaults = 0;
};

class Backup final : public IProjectBackup {
 public:
  OperationResult create(std::string_view) override { ++creates; return {OperationCode::Ok, "backup"}; }
  OperationResult restore(std::string_view) override { ++restores; return {OperationCode::Ok, "restored"}; }
  unsigned creates = 0, restores = 0;
};

class Storage final : public IStorageInspector {
 public:
  bool snapshot(StorageSnapshot& output) const override {
    output.total_bytes = 1000; output.free_bytes = 600; return true;
  }
};

InstalledProject installed(std::string id) {
  InstalledProject p;
  p.identity.id = std::move(id);
  p.state = ProjectState::Installed;
  return p;
}

PackageManifest package(std::string id) {
  PackageManifest p;
  p.identity.id = std::move(id);
  p.identity.version = "1.0";
  return p;
}

}  // namespace

int main() {
  Projects projects;
  Catalog catalog;
  Installer installer;
  Execution execution;
  Backup backup;
  Storage storage;
  ProjectManager manager(projects, catalog, installer, execution, backup, storage);

  catalog.packages.push_back(package("radio"));
  assert(manager.refreshCatalog().ok());
  assert(catalog.refreshes == 1);

  auto status = manager.install("radio");
  assert(status.ok() && installer.installs == 1);
  status = manager.install("missing");
  assert(status.code == OperationCode::NotFound);

  projects.records.push_back(installed("radio"));
  status = manager.install("radio");
  assert(status.code == OperationCode::AlreadyExists);
  assert(installer.installs == 1);

  assert(manager.update("radio").ok() && installer.updates == 1);
  assert(manager.launch("radio").ok() && execution.launches == 1);
  assert(manager.setDefault("radio").ok() && execution.defaults == 1);
  assert(manager.createBackup("radio").ok() && backup.creates == 1);
  assert(manager.restoreBackup("backup-1").ok() && backup.restores == 1);
  assert(manager.uninstall("radio").ok() && installer.uninstalls == 1);

  status = manager.launch("not-installed");
  assert(status.code == OperationCode::NotFound);
  status = manager.restoreBackup("");
  assert(status.code == OperationCode::InvalidPackage);

  StorageSnapshot snapshot;
  assert(manager.storageSnapshot(snapshot));
  assert(snapshot.total_bytes == 1000 && snapshot.free_bytes == 600);

  std::vector<InstalledProject> installed_list;
  assert(manager.installedProjects(installed_list));
  assert(installed_list.size() == 1);

  std::vector<PackageManifest> catalog_list;
  assert(manager.catalogProjects(catalog_list));
  assert(catalog_list.size() == 1);

  std::cout << "BOOT HUB project manager tests passed\n";
  return 0;
}
