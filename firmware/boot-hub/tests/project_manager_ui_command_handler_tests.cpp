#include "project_manager_ui_command_handler.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

namespace {
class Projects final : public IProjectRepository {
 public:
  bool list(std::vector<InstalledProject>& out) const override { out = rows; return true; }
  bool find(std::string_view id, InstalledProject& out) const override {
    for (const auto& row : rows) if (row.identity.id == id) { out = row; return true; }
    return false;
  }
  std::vector<InstalledProject> rows;
};
class Catalog final : public ICatalogProvider {
 public:
  OperationResult refresh() override { return {OperationCode::Ok, "refreshed"}; }
  bool list(std::vector<PackageManifest>& out) const override { out = rows; return true; }
  bool find(std::string_view id, PackageManifest& out) const override {
    for (const auto& row : rows) if (row.identity.id == id) { out = row; return true; }
    return false;
  }
  std::vector<PackageManifest> rows;
};
class Installer final : public IProjectInstaller {
 public:
  OperationResult install(const PackageManifest&) override {
    ++calls; return {OperationCode::NetworkUnavailable, "Downloader is not connected."};
  }
  OperationResult update(const PackageManifest&) override { return {OperationCode::Unsupported, "update"}; }
  OperationResult uninstall(std::string_view) override { return {OperationCode::Unsupported, "remove"}; }
  unsigned calls = 0;
};
class Execution final : public IProjectExecution {
 public:
  OperationResult launch(std::string_view) override { return {OperationCode::ExecutionUnavailable, "Boot handoff unavailable."}; }
  OperationResult setDefault(std::string_view) override { return {OperationCode::ExecutionUnavailable, "Boot handoff unavailable."}; }
};
class Backup final : public IProjectBackup {
 public:
  OperationResult create(std::string_view) override { return {OperationCode::BackupUnavailable, "Backup unavailable."}; }
  OperationResult restore(std::string_view) override { return {OperationCode::RestoreUnavailable, "Restore unavailable."}; }
};
class Storage final : public IStorageInspector {
 public:
  bool snapshot(StorageSnapshot& out) const override { out = {}; return true; }
};
}

int main() {
  Projects projects;
  InstalledProject installed;
  installed.identity = {"installed-radio", "Installed Radio", "1.0"};
  installed.image_size = 1234;
  installed.is_default = true;  // Legacy registry hint must not be authoritative.
  projects.rows.push_back(installed);

  Catalog catalog;
  PackageManifest available;
  available.identity = {"catalog-radio", "Catalog Radio", "2.0"};
  available.image_size = 5678;
  available.compatible_board_mask = CatalogBoardOspi;
  available.image_sha256 = std::string(64, 'a');
  available.package_uri = "https://example.invalid/radio.bin";
  catalog.rows.push_back(available);

  Installer installer;
  Execution execution;
  Backup backup;
  Storage storage;
  ProjectManager manager(projects, catalog, installer, execution, backup, storage);
  UiController controller(BoardVariant::Ospi);
  controller.setDefaultProject("journal-selected");
  ProjectManagerUiCommandHandler handler(manager, controller, BoardVariant::Ospi);

  assert(handler.refreshView());
  controller.shortPress();
  const auto installed_view = controller.snapshot();
  assert(installed_view.page == Page::Projects);
  // A stale registry default cannot replace the journal's selected project.
  assert(installed_view.rows.front().find("[Default]") == std::string::npos);

  // Even conflicting legacy flags cannot mutate the journal-backed selection.
  InstalledProject ambiguous = installed;
  ambiguous.identity = {"second-default", "Second Default", "1.0"};
  ambiguous.is_default = true;
  projects.rows.push_back(ambiguous);
  assert(handler.refreshView());
  const auto ambiguous_view = controller.snapshot();
  for (const auto& row : ambiguous_view.rows) {
    assert(row.find("[Default]") == std::string::npos);
  }

  projects.rows.pop_back();
  assert(handler.refreshView());
  const auto restored_view = controller.snapshot();
  assert(restored_view.rows.front().find("[Default]") == std::string::npos);
  controller.longPress();
  controller.rotate(1);
  controller.shortPress();
  assert(controller.page() == Page::Catalog);
  assert(controller.snapshot().rows.size() == 1);
  assert(controller.snapshot().rows.front().find("Catalog Radio") != std::string::npos);

  controller.shortPress();
  assert(controller.page() == Page::CatalogDetail);
  controller.shortPress();
  assert(controller.page() == Page::Confirm);
  controller.shortPress();
  const auto command = controller.takeCommand();
  assert(command.kind == CommandKind::Install);
  handler.handle(command);
  assert(installer.calls == 1);
  assert(controller.snapshot().status == "Downloader is not connected.");

  assert(handler.refreshView());
  controller.longPress();
  controller.longPress();
  controller.shortPress();
  assert(controller.page() == Page::Projects);
  assert(controller.snapshot().rows.size() == 1);
  assert(controller.snapshot().rows.front().find("Installed Radio") != std::string::npos);

  std::cout << "BOOT HUB UI command adapter tests passed\n";
}
