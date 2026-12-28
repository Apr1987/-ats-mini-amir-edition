#pragma once

#include "project_services.hpp"

#include <vector>

namespace amir::boot_hub {

// Device adapters are intentionally separate: downloader owns network I/O,
// verifier owns package authenticity, and image storage owns extent allocation.
class IPackageSource {
 public:
  virtual ~IPackageSource() = default;
  virtual OperationResult fetch(std::string_view uri,
                               std::vector<std::uint8_t>& image) = 0;
};

class IImageVerifier {
 public:
  virtual ~IImageVerifier() = default;
  virtual OperationResult verify(const PackageManifest& package,
                                 const std::vector<std::uint8_t>& image) = 0;
};

class IProjectRegistryWriter {
 public:
  virtual ~IProjectRegistryWriter() = default;
  virtual OperationResult add(const InstalledProject& project) = 0;
  virtual OperationResult replace(const InstalledProject& project) = 0;
  virtual OperationResult remove(std::string_view project_id) = 0;
};

class IProjectImageStore {
 public:
  virtual ~IProjectImageStore() = default;
  virtual OperationResult reserve(std::string_view allocation_id,
                                  std::uint32_t image_size,
                                  std::uint32_t& offset,
                                  std::uint32_t& allocated_length) = 0;
  virtual OperationResult write(std::uint32_t offset,
                                const std::vector<std::uint8_t>& image) = 0;
  virtual OperationResult release(std::string_view allocation_id) = 0;
  virtual bool snapshot(StorageSnapshot& output) const = 0;
};

// Coordinates the first end-to-end install/update/uninstall workflow.
// Power-fail recovery and durable transaction journaling are deliberately
// outside this first product-skeleton milestone.
class RepositoryProjectInstaller final : public IProjectInstaller,
                                         public IStorageInspector {
 public:
  RepositoryProjectInstaller(IPackageSource& source, IImageVerifier& verifier,
                             IProjectRepository& projects,
                             IProjectRegistryWriter& registry,
                             IProjectImageStore& images) noexcept;

  OperationResult install(const PackageManifest& package) override;
  OperationResult update(const PackageManifest& package) override;
  OperationResult uninstall(std::string_view project_id) override;
  bool snapshot(StorageSnapshot& output) const override;

 private:
  OperationResult stage(const PackageManifest& package,
                        InstalledProject& staged,
                        std::string& allocation_id);
  static std::string allocationId(const PackageManifest& package);

  IPackageSource& source_;
  IImageVerifier& verifier_;
  IProjectRepository& projects_;
  IProjectRegistryWriter& registry_;
  IProjectImageStore& images_;
};

}  // namespace amir::boot_hub
