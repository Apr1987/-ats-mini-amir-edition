#include "registry_project_availability.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

class Projects final : public IProjectRepository {
 public:
  bool list(std::vector<InstalledProject>& out) const override { out = rows; return true; }
  bool find(std::string_view id, InstalledProject& out) const override {
    for (const auto& row : rows) if (row.identity.id == id) { out = row; return true; }
    return false;
  }
  std::vector<InstalledProject> rows;
};

int main() {
  Projects projects;
  InstalledProject p;
  p.identity = {"radio", "Radio", "1.0"};
  p.image_size = 1000;
  p.image_sha256 = std::string(64, 'a');
  p.storage_offset = 64U * 1024U;
  p.storage_length = 4096U;
  p.compatible_board_mask = 0x01U;
  p.image_verified = true;
  p.state = ProjectState::Installed;
  projects.rows.push_back(p);

  RegistryProjectAvailability disabled_by_default(projects, 0x01U);
  assert(!disabled_by_default.isLaunchable("radio"));
  RegistryProjectAvailability ospi(projects, 0x01U, true);
  RegistryProjectAvailability qspi(projects, 0x02U, true);
  assert(ospi.isLaunchable("radio"));
  assert(!qspi.isLaunchable("radio"));
  assert(!ospi.isLaunchable("missing"));

  projects.rows[0].image_verified = false;  // Legacy/unverified record.
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].compatible_board_mask = 0;
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].storage_offset = 1024U;
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].image_sha256 = "not-a-digest";
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].image_size = 3U;  // ESP app images need at least one aligned word.
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].image_size = 1001U;  // ROM SHA helpers require 32-bit alignment.
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].image_size = CatalogRepository::kMaxImageBytes + 1U;
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].storage_length = 1001U;  // Extents must be erase aligned.
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].storage_offset = UINT32_MAX - 4095U;
  projects.rows[0].storage_length = 8192U;  // Reject uint32 extent overflow.
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].state = ProjectState::UpdateAvailable;
  assert(!ospi.isLaunchable("radio"));
  projects.rows[0] = p;
  projects.rows[0].compatible_board_mask = 0x80U;
  assert(!ospi.isLaunchable("radio"));

  std::cout << "BOOT HUB registry project availability tests passed\n";
}
