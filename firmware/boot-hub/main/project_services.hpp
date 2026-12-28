#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace amir::boot_hub {

// Storage-neutral domain contracts. These types describe intent and metadata;
// they do not perform flash I/O or make assumptions about partition layout.
enum class ProjectState : std::uint8_t {
  Available,
  Installed,
  UpdateAvailable,
  Incompatible,
  Invalid
};

enum class OperationCode : std::uint8_t {
  Ok,
  NotFound,
  AlreadyExists,
  IncompatibleBoard,
  InsufficientSpace,
  InvalidPackage,
  VerificationFailed,
  NetworkUnavailable,
  StorageUnavailable,
  ExecutionUnavailable,
  BackupUnavailable,
  RestoreUnavailable,
  Busy,
  Unsupported
};

struct OperationResult {
  OperationCode code = OperationCode::Unsupported;
  std::string message;

  bool ok() const noexcept { return code == OperationCode::Ok; }
};

struct ProjectIdentity {
  std::string id;
  std::string name;
  std::string version;
};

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
  ProjectState state = ProjectState::Installed;
  bool is_default = false;
};

struct StorageSnapshot {
  std::uint64_t total_bytes = 0;
  std::uint64_t reserved_bytes = 0;
  std::uint64_t used_bytes = 0;
  std::uint64_t free_bytes = 0;
  std::uint64_t largest_free_extent = 0;
  std::size_t installed_project_count = 0;
};

class IProjectRepository {
 public:
  virtual ~IProjectRepository() = default;
  virtual bool list(std::vector<InstalledProject>& output) const = 0;
  virtual bool find(std::string_view project_id,
                    InstalledProject& output) const = 0;
};

class ICatalogProvider {
 public:
  virtual ~ICatalogProvider() = default;
  virtual OperationResult refresh() = 0;
  virtual bool list(std::vector<PackageManifest>& output) const = 0;
  virtual bool find(std::string_view project_id,
                    PackageManifest& output) const = 0;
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
