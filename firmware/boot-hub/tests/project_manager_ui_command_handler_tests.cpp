#include "project_manager_ui_command_handler.hpp"
#include "registry_project_availability.hpp"

#include <algorithm>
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
  bool loadDetails(std::string_view id, CatalogProjectDetails& out) const override {
    for (const auto& row : rows) if (row.identity.id == id) {
      out.maintainer = "Community";
      out.description = "Catalog release details.";
      out.repository_url = "https://example.invalid/project";
      out.release_url = row.package_uri;
      out.image_sha256 = row.image_sha256;
      return true;
    }
    return false;
  }
  bool listEntries(std::vector<CatalogProjectEntry>& out) const override {
    if (!ICatalogProvider::listEntries(out)) return false;
    out.push_back(informational);
    return true;
  }
  CatalogProjectEntry informational;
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
  OperationResult setDefault(std::string_view id) override {
    last_default = std::string(id);
    return allow_default ? OperationResult{OperationCode::Ok, "preferred project committed"}
                         : OperationResult{OperationCode::ExecutionUnavailable, "Boot journal unavailable."};
  }
  bool allow_default = false;
  std::string last_default;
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
  installed.image_size = 1236;
  installed.image_sha256 = std::string(64, 'b');
  installed.storage_offset = 64U * 1024U;
  installed.storage_length = 4096U;
  installed.compatible_board_mask = CatalogBoardOspi;
  installed.image_verified = true;
  installed.state = ProjectState::Installed;
  installed.is_default = true;
  projects.rows.push_back(installed);

  Catalog catalog;
  PackageManifest available;
  available.identity = {"catalog-radio", "Catalog Radio", "2.0"};
  available.image_size = 5676;
  available.compatible_board_mask = CatalogBoardOspi;
  available.image_sha256 = std::string(64, 'a');
  available.package_uri = "https://example.invalid/radio.bin";
  catalog.rows.push_back(available);

  PackageManifest malformed_url = available;
  malformed_url.identity.id = "bad-url-radio";
  malformed_url.package_uri = "https://bad host/radio.bin";
  catalog.rows.push_back(malformed_url);
  PackageManifest malformed_digest = available;
  malformed_digest.identity.id = "bad-digest-radio";
  malformed_digest.image_sha256 = "not-a-sha256";
  catalog.rows.push_back(malformed_digest);
  catalog.informational.summary.id = "info-radio";
  catalog.informational.summary.name = "Info Radio";
  catalog.informational.summary.board_mask = CatalogBoardOspi;
  catalog.informational.summary.installable = false;
  catalog.informational.summary.usb_only = true;
  catalog.informational.details.maintainer = "Community";
  catalog.informational.details.description = "Informational only.";

  Installer installer;
  Execution execution;
  Backup backup;
  Storage storage;
  ProjectManager manager(projects, catalog, installer, execution, backup, storage);
  UiController controller(BoardVariant::Ospi);
  controller.setDefaultProject("journal-selected");
  RegistryProjectAvailability launch_policy(projects, CatalogBoardOspi, true);
  ProjectManagerUiCommandHandler handler(
      manager, controller, BoardVariant::Ospi, launch_policy);

  assert(handler.refreshView());

  // The installed-project detail menu must use the exact same launchability
  // authority as BootControlService, not a UI-only hard-coded flag.
  UiController enabled_controller(BoardVariant::Ospi);
  ProjectManagerUiCommandHandler enabled_handler(
      manager, enabled_controller, BoardVariant::Ospi, launch_policy);
  assert(enabled_handler.refreshView());
  enabled_controller.shortPress();
  enabled_controller.shortPress();
  const auto enabled_detail = enabled_controller.snapshot();
  assert(std::find(enabled_detail.rows.begin(), enabled_detail.rows.end(),
                   "Launch") != enabled_detail.rows.end());

  RegistryProjectAvailability disabled_policy(projects, CatalogBoardOspi, false);
  UiController disabled_controller(BoardVariant::Ospi);
  ProjectManagerUiCommandHandler disabled_handler(
      manager, disabled_controller, BoardVariant::Ospi, disabled_policy);
  assert(disabled_handler.refreshView());
  disabled_controller.shortPress();
  disabled_controller.shortPress();
  const auto disabled_detail = disabled_controller.snapshot();
  assert(std::find(disabled_detail.rows.begin(), disabled_detail.rows.end(),
                   "Launch") == disabled_detail.rows.end());

  controller.shortPress();
  assert(controller.snapshot().page == Page::Projects);
  assert(controller.snapshot().rows.front().find("[Default]") == std::string::npos);

  InstalledProject ambiguous = installed;
  ambiguous.identity = {"second-default", "Second Default", "1.0"};
  ambiguous.is_default = true;
  projects.rows.push_back(ambiguous);
  assert(handler.refreshView());
  for (const auto& row : controller.snapshot().rows)
    assert(row.find("[Default]") == std::string::npos);
  projects.rows.pop_back();

  // A failed journal write must not move the UI's preferred-project marker.
  handler.handle({CommandKind::SetDefault, "installed-radio"});
  assert(controller.snapshot().rows.front().find("[Default]") == std::string::npos);

  // The marker moves only after the execution adapter confirms durable commit.
  execution.allow_default = true;
  handler.handle({CommandKind::SetDefault, "installed-radio"});
  assert(execution.last_default == "installed-radio");
  assert(controller.snapshot().rows.front().find("[Default]") != std::string::npos);

  controller.longPress();
  controller.rotate(1);
  controller.shortPress();
  assert(controller.page() == Page::Catalog);
  assert(controller.snapshot().rows.size() == 2);
  assert(controller.snapshot().rows.front().find("Catalog Radio") != std::string::npos);
  assert(controller.snapshot().rows.back().find("Info Radio") != std::string::npos);
  assert(controller.snapshot().rows.back().find("USB") != std::string::npos);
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
