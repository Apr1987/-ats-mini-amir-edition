#include "ui_controller.hpp"

#include <cassert>
#include <iostream>
#include <utility>

using namespace amir::boot_hub;

static ProjectInfo installed(const char* id, const char* name, bool launchable = true) {
  ProjectInfo p;
  p.id = id; p.name = name; p.version = "1.0"; p.board = BoardVariant::Ospi;
  p.installed = true; p.launchable = launchable; p.status = "Ready";
  return p;
}

static ProjectInfo catalog(const char* id, const char* name, bool featured, bool installable,
                           BoardVariant board) {
  ProjectInfo p;
  p.id = id; p.name = name; p.version = "2.0"; p.board = board;
  p.installable = installable; p.featured = featured; p.status = "Verified";
  return p;
}

class AuthoritativeAvailability final : public IProjectAvailability {
 public:
  bool isLaunchable(std::string_view project_id) const override {
    return project_id == "verified-radio";
  }
};

int main() {
  // The UI must derive its Launch action from the same authority that
  // BootPolicy uses, never from an untrusted caller-supplied boolean.
  UiController authoritative(BoardVariant::Ospi);
  AuthoritativeAvailability availability;
  authoritative.setInstalledProjects(
      {installed("unverified-radio", "Unverified Radio"),
       installed("verified-radio", "Verified Radio")},
      availability);
  authoritative.shortPress();
  assert(authoritative.page() == Page::Projects);
  authoritative.shortPress();
  assert(authoritative.page() == Page::ProjectDetail);
  assert(authoritative.snapshot().rows.front() == "Set as Default");
  authoritative.longPress();
  authoritative.rotate(1);
  authoritative.shortPress();
  assert(authoritative.page() == Page::ProjectDetail);
  assert(authoritative.snapshot().rows.front() == "Launch");


  UiController empty_ui(BoardVariant::Ospi);
  empty_ui.shortPress();
  assert(empty_ui.snapshot().rows.front() == "No projects installed");
  assert(empty_ui.snapshot().total_rows == 1);
  empty_ui.shortPress();
  assert(empty_ui.snapshot().status == "No projects installed");
  empty_ui.longPress();
  empty_ui.rotate(1);
  empty_ui.shortPress();
  assert(empty_ui.snapshot().rows.front() == "Catalog unavailable");
  assert(empty_ui.snapshot().total_rows == 2);
  empty_ui.rotate(1);
  empty_ui.shortPress();
  assert(empty_ui.page() == Page::Wifi);

  UiController ui(BoardVariant::Ospi);
  ui.setInstalledProjects({installed("amir", "AMIR EDITION"), installed("other", "Other Radio")});
  UiController default_ui(BoardVariant::Ospi);
  default_ui.setInstalledProjects({installed("amir", "AMIR EDITION"),
                                   installed("other", "Other Radio")});
  default_ui.setDefaultProject("other");
  default_ui.shortPress();
  default_ui.rotate(1);
  assert(default_ui.snapshot().rows[1].find("[Default]") != std::string::npos);
  ui.setCatalogProjects({
      catalog("third", "Third Party", false, true, BoardVariant::Ospi),
      catalog("amir-next", "AMIR EDITION", true, true, BoardVariant::Ospi),
      catalog("wrong-board", "Wrong Board", false, true, BoardVariant::Qspi),
  });

  auto view = ui.snapshot();
  assert(view.page == Page::Home);
  assert(view.title == "AMIR BOOT HUB");
  assert(view.rows.size() == 8);
  assert(view.rows.back() == "Power & Restart");

  UiController storage_ui(BoardVariant::Ospi);
  StorageSnapshot storage{};
  storage.total_bytes = 8U * 1024U * 1024U;
  storage.reserved_bytes = 64U * 1024U;
  storage.used_bytes = 1U * 1024U * 1024U;
  storage.free_bytes = 7U * 1024U * 1024U;
  storage.largest_free_extent = 6U * 1024U * 1024U;
  storage.installed_project_count = 2;
  storage_ui.setStorageSnapshot(storage, true);
  storage_ui.rotate(2);
  storage_ui.shortPress();
  const auto storage_view = storage_ui.snapshot();
  assert(storage_view.page == Page::Storage);
  assert(storage_view.rows.front() == "Pool: Ready");
  assert(storage_view.rows[1] == "Capacity: 8.0 MiB");
  assert(storage_view.rows[2] == "Reserved: 64.0 KiB");
  assert(storage_view.rows[6] == "Projects: 2");
  storage_ui.rotate(7);
  assert(storage_ui.snapshot().selected == 7);
  storage_ui.shortPress();
  assert(storage_ui.page() == Page::Home);
  UiController unavailable_storage(BoardVariant::Ospi);
  unavailable_storage.rotate(2);
  unavailable_storage.shortPress();
  assert(unavailable_storage.snapshot().rows.front() ==
         "Project pool unavailable");
  unavailable_storage.rotate(2);
  unavailable_storage.shortPress();
  assert(unavailable_storage.page() == Page::Home);

  UiController shell(BoardVariant::Ospi);
  shell.rotate(4);
  shell.shortPress();
  assert(shell.page() == Page::BackupRestore);
  assert(shell.snapshot().rows[0] == "Backup via USB Host");
  assert(shell.snapshot().rows[1] == "Restore via USB Host");
  shell.shortPress();
  assert(shell.snapshot().status == "Use host USB client for project-image backup; not full-flash");
  shell.rotate(2);
  shell.shortPress();
  assert(shell.page() == Page::Home);
  shell.rotate(1);
  shell.shortPress();
  assert(shell.page() == Page::Catalog);

  ui.shortPress();
  assert(ui.page() == Page::Projects);
  ui.shortPress();
  assert(ui.page() == Page::ProjectDetail);
  assert(ui.snapshot().rows.front() == "Launch");
  ui.shortPress();
  auto cmd = ui.takeCommand();
  assert(cmd.kind == CommandKind::Launch && cmd.project_id == "amir");
  assert(ui.snapshot().status == "Request queued");

  ui.longPress();
  assert(ui.page() == Page::Projects);
  assert(ui.snapshot().selected == 0);
  ui.longPress();
  assert(ui.page() == Page::Home);

  ui.rotate(1);
  ui.shortPress();
  assert(ui.page() == Page::Catalog);
  view = ui.snapshot();
  assert(view.rows.front().find("* AMIR EDITION") == 0);
  UiController paged(BoardVariant::Ospi);
  std::vector<ProjectInfo> many;
  for (int i = 0; i < 40; ++i) {
    many.push_back(catalog(("project-" + std::to_string(i)).c_str(),
                           ("Project " + std::to_string(i)).c_str(), i == 0,
                           true, BoardVariant::Ospi));
  }
  paged.setCatalogProjects(std::move(many));
  paged.rotate(1);
  paged.shortPress();
  for (int i = 0; i < 12; ++i) paged.rotate(1);
  view = paged.snapshot();
  assert(view.total_rows == 40);
  assert(view.rows.size() == 5);
  assert(view.first_row == 8);
  assert(view.selected == 12);

  // Large-catalog refresh preserves the selected project by stable ID even
  // when featured sorting changes its numeric index.
  UiController stress(BoardVariant::Ospi);
  std::vector<ProjectInfo> stress_projects;
  stress_projects.reserve(1000);
  for (int i = 0; i < 1000; ++i) {
    const auto id = "stress-" + std::to_string(i);
    const auto name = "Stress Project " + std::to_string(i);
    stress_projects.push_back(catalog(id.c_str(), name.c_str(), false, true,
                                      BoardVariant::Ospi));
  }
  stress.setCatalogProjects(std::move(stress_projects));
  stress.rotate(1);
  stress.shortPress();
  stress.rotate(500);
  view = stress.snapshot();
  assert(view.total_rows == 1000);
  assert(view.rows.size() == 5);
  assert(view.rows[view.selected - view.first_row].find("Stress Project 500") !=
         std::string::npos);
  std::vector<ProjectInfo> refreshed_stress;
  refreshed_stress.reserve(1000);
  for (int i = 0; i < 1000; ++i) {
    const auto id = "stress-" + std::to_string(i);
    const auto name = "Stress Project " + std::to_string(i);
    refreshed_stress.push_back(catalog(id.c_str(), name.c_str(), i == 999, true,
                                       BoardVariant::Ospi));
  }
  stress.setCatalogProjects(std::move(refreshed_stress));
  view = stress.snapshot();
  assert(view.total_rows == 1000);
  assert(view.rows.size() == 5);
  assert(view.rows[view.selected - view.first_row].find("Stress Project 500") !=
         std::string::npos);

  // A catalog refresh must invalidate an open detail reference rather than
  // silently binding the old index to a different project.
  UiController refreshed(BoardVariant::Ospi);
  refreshed.setCatalogProjects({
      catalog("old-entry", "Old Entry", false, true, BoardVariant::Ospi),
      catalog("next-entry", "Next Entry", false, true, BoardVariant::Ospi),
  });
  refreshed.rotate(1);
  refreshed.shortPress();
  assert(refreshed.page() == Page::Catalog);
  refreshed.shortPress();
  assert(refreshed.page() == Page::CatalogDetail);
  refreshed.setCatalogProjects({
      catalog("replacement", "Replacement", false, true, BoardVariant::Ospi),
  });
  assert(refreshed.page() == Page::Catalog);
  assert(refreshed.snapshot().total_rows == 1);
  refreshed.shortPress();
  assert(refreshed.takeCommand().kind == CommandKind::None);
  ui.rotate(2);
  ui.shortPress();
  assert(ui.page() == Page::CatalogDetail);
  assert(ui.snapshot().rows.size() == 1);
  assert(ui.snapshot().rows.front() == "Back");

  ui.longPress();
  // Featured projects are sorted first, so move back one row to select
  // the non-featured installable project after the unavailable-board entry.
  ui.rotate(-1);
  ui.shortPress();
  assert(ui.page() == Page::CatalogDetail);
  assert(ui.snapshot().rows.front() == "Install");
  ui.shortPress();
  assert(ui.page() == Page::Confirm);
  ui.rotate(1);
  ui.shortPress();
  assert(ui.page() == Page::CatalogDetail);
  assert(ui.snapshot().rows.front() == "Install");
  ui.shortPress();
  assert(ui.page() == Page::Confirm);
  ui.rotate(1);
  ui.shortPress();
  assert(ui.page() == Page::CatalogDetail);
  assert(ui.takeCommand().kind == CommandKind::None);

  ui.shortPress();
  assert(ui.page() == Page::Confirm);
  ui.shortPress();
  cmd = ui.takeCommand();
  assert(cmd.kind == CommandKind::Install && cmd.project_id == "third");

  ui.startAutoStartCountdown("amir", 5000);
  ui.tick(2000);
  assert(ui.snapshot().countdown_ms == 3000);
  ui.rotate(1);
  assert(ui.snapshot().countdown_ms == 0);
  assert(ui.takeCommand().kind == CommandKind::None);

  ui.startAutoStartCountdown("amir", 1000);
  ui.tick(1000);
  cmd = ui.takeCommand();
  assert(cmd.kind == CommandKind::Launch && cmd.project_id == "amir");

  ui.startAutoStartCountdown("missing", 1000);
  assert(ui.snapshot().countdown_ms == 0);

  UiController detail_ui(BoardVariant::Ospi);
  CatalogProjectEntry detail_entry;
  detail_entry.summary.id = "details-radio";
  detail_entry.summary.name = "Details Radio";
  detail_entry.summary.version = "2.0";
  detail_entry.summary.image_size = 512U * 1024U;
  detail_entry.summary.board_mask = CatalogBoardOspi;
  detail_entry.summary.installable = true;
  detail_entry.details.maintainer = "Community";
  detail_entry.details.description = "A community firmware release.";
  detail_entry.details.repository_url = "https://example.invalid/project";
  detail_entry.details.release_url = "https://example.invalid/release.bin";
  detail_entry.details.image_sha256 = std::string(64, 'a');
  detail_ui.setCatalogDocument({std::move(detail_entry)});
  detail_ui.rotate(1);
  detail_ui.shortPress();
  assert(detail_ui.page() == Page::Catalog);
  detail_ui.shortPress();
  assert(detail_ui.page() == Page::CatalogDetail);
  assert(detail_ui.snapshot().status.find("Community") != std::string::npos);
  assert(detail_ui.snapshot().status.find("A community firmware release.") !=
         std::string::npos);

  UiController power_ui(BoardVariant::Ospi);
  power_ui.rotate(7);
  power_ui.shortPress();
  assert(power_ui.page() == Page::Power);
  assert(power_ui.snapshot().rows[0] == "Restart Radio");
  power_ui.shortPress();
  assert(power_ui.page() == Page::PowerConfirm);
  power_ui.shortPress();
  assert(power_ui.takeCommand().kind == CommandKind::Restart);

  UiController cancel_power_ui(BoardVariant::Ospi);
  cancel_power_ui.rotate(7);
  cancel_power_ui.shortPress();
  cancel_power_ui.shortPress();
  assert(cancel_power_ui.page() == Page::PowerConfirm);
  cancel_power_ui.longPress();
  assert(cancel_power_ui.page() == Page::Power);
  assert(cancel_power_ui.takeCommand().kind == CommandKind::None);

  power_ui.rotate(1);
  power_ui.shortPress();
  power_ui.shortPress();
  assert(power_ui.takeCommand().kind == CommandKind::LowPowerShutdown);

  power_ui.rotate(2);
  power_ui.shortPress();
  assert(power_ui.page() == Page::Home);
  assert(power_ui.takeCommand().kind == CommandKind::None);

  UiController emergency_ui(BoardVariant::Ospi);
  emergency_ui.rotate(7);
  emergency_ui.shortPress();
  emergency_ui.rotate(3);
  emergency_ui.shortPress();
  emergency_ui.shortPress();
  assert(emergency_ui.takeCommand().kind == CommandKind::EmergencyRestart);

  UiController auto_shutdown_ui(BoardVariant::Ospi);
  auto_shutdown_ui.rotate(7);
  auto_shutdown_ui.shortPress();
  auto_shutdown_ui.rotate(4);
  auto_shutdown_ui.shortPress();
  assert(auto_shutdown_ui.takeCommand().kind == CommandKind::SetAutoShutdown);
  auto_shutdown_ui.rotate(1);
  auto_shutdown_ui.shortPress();
  assert(auto_shutdown_ui.takeCommand().project_id == "300");
  auto_shutdown_ui.rotate(3);
  auto_shutdown_ui.shortPress();
  assert(auto_shutdown_ui.page() == Page::Home);

  std::cout << "BOOT HUB UI model tests passed\n";
  return 0;
}
