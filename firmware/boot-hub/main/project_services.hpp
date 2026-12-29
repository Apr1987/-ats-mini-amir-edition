#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

#include "catalog_repository.hpp"

namespace amir::boot_hub {

enum class ProjectState : std::uint8_t {
  Available, Installed, UpdateAvailable, Incompatible, Invalid
};
enum class OperationCode : std::uint8_t {
  Ok, NotFound, AlreadyExists, IncompatibleBoard, InsufficientSpace,
  InvalidPackage, VerificationFailed, NetworkUnavailable, StorageUnavailable,
  ExecutionUnavailable, BackupUnavailable, RestoreUnavailable, Busy, Unsupported,
  PolicyRejected, CommitUncertain
};
struct OperationResult {
  OperationCode code = OperationCode::Unsupported;
  std::string message;
  bool ok() const noexcept { return code == OperationCode::Ok; }
};
struct ProjectIdentity { std::string id; std::string name; std::string version; };
struct PackageManifest {
  ProjectIdentity identity;
  std::uint32_t image_size = 0;
  std::uint8_t compatible_board_mask = 0;
  std::string image_sha256;
  std::string package_uri;
};
struct InstalledProject {
  ProjectIdentity identity;
  std::uint32_t image_size = 0;
  std::string image_sha256;
  std::uint32_t storage_offset = 0;
  std::uint32_t storage_length = 0;
  std::uint8_t compatible_board_mask = 0;
  // Package verifier accepted the downloaded bytes before storage. This is
  // not a read-back hash check and does not by itself authorize boot execution.
  bool image_verified = false;
  ProjectState state = ProjectState::Installed;
  bool is_default = false;
};
struct StorageSnapshot {
  std::uint64_t total_bytes = 0, reserved_bytes = 0, used_bytes = 0,
                free_bytes = 0, largest_free_extent = 0;
  std::size_t installed_project_count = 0;
};
class IProjectRepository {
 public:
  virtual ~IProjectRepository() = default;
  virtual bool list(std::vector<InstalledProject>& output) const = 0;
  virtual bool find(std::string_view project_id, InstalledProject& output) const = 0;
};
class ICatalogProvider {
 public:
  virtual ~ICatalogProvider() = default;
  virtual OperationResult refresh() = 0;
  virtual bool list(std::vector<PackageManifest>& output) const = 0;
  virtual bool find(std::string_view project_id, PackageManifest& output) const = 0;
  // Display includes informational and USB-only entries, not just installable packages.
  virtual bool listEntries(std::vector<CatalogProjectEntry>& output) const {
    output.clear();
    std::vector<PackageManifest> packages;
    if (!list(packages)) return false;
    output.reserve(packages.size());
    for (const auto& package : packages) {
      if (package.image_size == 0U ||
          package.image_size > CatalogRepository::kMaxImageBytes ||
          package.compatible_board_mask == CatalogBoardNone ||
          (package.compatible_board_mask & ~CatalogRepository::kKnownBoardMask) != 0U ||
          !CatalogRepository::validHttpsUrl(package.package_uri) ||
          !CatalogRepository::validSha256(package.image_sha256)) continue;
      CatalogProjectEntry entry;
      entry.summary.id = package.identity.id;
      entry.summary.name = package.identity.name;
      entry.summary.version = package.identity.version;
      entry.summary.image_size = package.image_size;
      entry.summary.board_mask = package.compatible_board_mask;
      entry.summary.installable = true;
      entry.details.maintainer = "Unknown";
      entry.details.release_url = package.package_uri;
      entry.details.image_sha256 = package.image_sha256;
      CatalogProjectDetails details;
      if (loadDetails(package.identity.id, details)) {
        if (details.maintainer.empty()) details.maintainer = "Unknown";
        if (details.release_url.empty() ||
            !CatalogRepository::validHttpsUrl(details.release_url))
          details.release_url = package.package_uri;
        if (details.image_sha256.empty() ||
            !CatalogRepository::validSha256(details.image_sha256))
          details.image_sha256 = package.image_sha256;
        if (!details.repository_url.empty() &&
            !CatalogRepository::validHttpsUrl(details.repository_url))
          details.repository_url.clear();
        if (!details.notes_url.empty() &&
            !CatalogRepository::validHttpsUrl(details.notes_url))
          details.notes_url.clear();
        entry.details = std::move(details);
      }
      output.push_back(std::move(entry));
    }
    return true;
  }
  virtual bool loadDetails(std::string_view,
                           CatalogProjectDetails& output) const {
    output = {};
    return false;
  }
};
class IProjectInstaller {
 public:
  virtual ~IProjectInstaller() = default;
  virtual OperationResult install(const PackageManifest& package) = 0;
  virtual OperationResult update(const PackageManifest& package) = 0;
  virtual OperationResult uninstall(std::string_view project_id) = 0;
};
class IProjectExecution {
 public:
  virtual ~IProjectExecution() = default;
  virtual OperationResult launch(std::string_view project_id) = 0;
  virtual OperationResult setDefault(std::string_view project_id) = 0;
};
class IProjectBackup {
 public:
  virtual ~IProjectBackup() = default;
  virtual OperationResult create(std::string_view project_id) = 0;
  virtual OperationResult restore(std::string_view backup_id) = 0;
};
class IStorageInspector {
 public:
  virtual ~IStorageInspector() = default;
  virtual bool snapshot(StorageSnapshot& output) const = 0;
};
}  // namespace amir::boot_hub
