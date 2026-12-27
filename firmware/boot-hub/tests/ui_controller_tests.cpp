#include "ui_controller.hpp"

#include <cassert>
#include <iostream>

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

int main() {
  UiController ui(BoardVariant::Ospi);
  ui.setInstalledProjects({installed("amir", "AMIR EDITION"), installed("other", "Other Radio")});
  ui.setCatalogProjects({
      catalog("third", "Third Party", false, true, BoardVariant::Ospi),
      catalog("amir-next", "AMIR EDITION", true, true, BoardVariant::Ospi),
      catalog("wrong-board", "Wrong Board", false, true, BoardVariant::Qspi),
  });

  auto view = ui.snapshot();
  assert(view.page == Page::Home);
  assert(view.title == "AMIR BOOT HUB");
  assert(view.rows.size() == 7);

  ui.shortPress();
  assert(ui.page() == Page::Projects);
  ui.shortPress();
  assert(ui.page() == Page::ProjectDetail);
  assert(ui.snapshot().rows.front() == "Launch");
  ui.shortPress();
  auto cmd = ui.takeCommand();
  assert(cmd.kind == CommandKind::Launch && cmd.project_id == "amir");

  ui.longPress();
  assert(ui.page() == Page::Projects);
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
  ui.rotate(1);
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

  std::cout << "BOOT HUB UI model tests passed\n";
  return 0;
}
