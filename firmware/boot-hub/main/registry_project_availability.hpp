#pragma once

#include "boot_policy.hpp"
#include "catalog_repository.hpp"
#include "project_services.hpp"

#include <cstdint>
#include <string_view>

namespace amir::boot_hub {

// Fail-closed availability authority for BootPolicy. The board mask is supplied
// by the compile-time board profile; all project metadata comes from the durable
// registry. Legacy records without verifier evidence remain non-launchable.
// This adapter is disabled by default: package verification alone is not a
// bootable image handoff. Callers must explicitly prove the execution backend.
class RegistryProjectAvailability final : public IProjectAvailability {
 public:
  RegistryProjectAvailability(const IProjectRepository& repository,
                              std::uint8_t board_mask,
                              bool execution_backend_ready = false) noexcept
      : repository_(repository), board_mask_(board_mask),
        execution_backend_ready_(execution_backend_ready) {}

  bool isLaunchable(std::string_view project_id) const override {
    if (!execution_backend_ready_ || project_id.empty() || board_mask_ == 0 ||
        (board_mask_ & static_cast<std::uint8_t>(~0x07U)) != 0) {
      return false;
    }

    InstalledProject project;
    if (!repository_.find(project_id, project)) return false;
    if (project.state != ProjectState::Installed || !project.image_verified ||
        project.compatible_board_mask == 0 ||
        (project.compatible_board_mask & board_mask_) == 0 ||
        (project.compatible_board_mask & static_cast<std::uint8_t>(~0x07U)) != 0) {
      return false;
    }
    if (std::string_view(project.identity.id) != project_id || project.image_size < 4U ||
        project.image_size > CatalogRepository::kMaxImageBytes ||
        (project.image_size & 3U) != 0U ||
        project.storage_length < project.image_size ||
        project.storage_offset < 64U * 1024U ||
        project.storage_offset % 4096U != 0 ||
        project.storage_length % 4096U != 0 ||
        static_cast<std::uint64_t>(project.storage_offset) +
                project.storage_length > UINT32_MAX ||
        project.image_sha256.size() != 64U) {
      return false;
    }
    for (const char c : project.image_sha256) {
      const bool digit = c >= '0' && c <= '9';
      const bool lower = c >= 'a' && c <= 'f';
      const bool upper = c >= 'A' && c <= 'F';
      if (!digit && !lower && !upper) return false;
    }
    return true;
  }

 private:
  const IProjectRepository& repository_;
  const std::uint8_t board_mask_;
  // Must remain false until a real boot handoff implementation is integrated
  // and its target partition/rollback behavior is validated on supported hardware.
  const bool execution_backend_ready_;
};

}  // namespace amir::boot_hub
