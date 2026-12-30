#pragma once

#include "project_services.hpp"

#include <vector>

namespace amir::boot_hub {

// Device adapters are intentionally separate: downloader owns network I/O,
// verifier owns package authenticity, and image storage owns extent allocation.
class IPackageChunkSink {
 public:
  virtual ~IPackageChunkSink() = default;
  virtual OperationResult consume(const std::uint8_t* bytes, std::size_t size) = 0;
};
class IPackageSource {
 public:
  virtual ~IPackageSource() = default;
  virtual OperationResult fetch(std::string_view uri,
                               std::vector<std::uint8_t>& image) = 0;
  // Streaming sources override both methods. The compatibility default is
  // deliberately bounded at the sink boundary but may use the legacy vector.
  virtual bool supportsStreaming() const noexcept { return false; }
  virtual OperationResult fetchChunks(std::string_view uri, IPackageChunkSink& sink);
};

class IImageVerifier {
 public:
  virtual ~IImageVerifier() = default;
  virtual OperationResult verify(const PackageManifest& package,
                                 const std::vector<std::uint8_t>& image) = 0;
  virtual bool supportsStreaming() const noexcept { return false; }
  virtual OperationResult begin(const PackageManifest&) {
    return {OperationCode::Unsupported, "Streaming verification is unavailable."};
  }
  virtual OperationResult update(const std::uint8_t*, std::size_t) {
    return {OperationCode::Unsupported, "Streaming verification is unavailable."};
  }
  virtual OperationResult finish() {
    return {OperationCode::Unsupported, "Streaming verification is unavailable."};
  }
  virtual void abort() noexcept {}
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
  virtual bool supportsStreaming() const noexcept { return false; }
  virtual OperationResult beginWrite(std::uint32_t, std::uint32_t) {
    return {OperationCode::Unsupported, "Streaming flash writes are unavailable."};
  }
  virtual OperationResult writeChunk(std::uint32_t, const std::uint8_t*, std::size_t) {
    return {OperationCode::Unsupported, "Streaming flash writes are unavailable."};
  }
  virtual OperationResult finishWrite() {
    return {OperationCode::Unsupported, "Streaming flash writes are unavailable."};
  }
  virtual void abortWrite() noexcept {}
  // Optional bounded read-back path. Production flash storage implements this;
  // host fakes may opt out when they model only the write contract.
  virtual bool supportsReadbackVerification() const noexcept { return false; }
  virtual OperationResult readChunk(std::uint32_t, std::uint32_t, std::uint8_t*, std::size_t) {
    return {OperationCode::Unsupported, "Image read-back is unavailable."};
  }
  virtual OperationResult release(std::string_view allocation_id) = 0;
  virtual bool snapshot(StorageSnapshot& output) const = 0;
};

// Coordinates the first end-to-end install/update/uninstall workflow.
// Registry-bank commit is the publication point. On reboot, the allocator is
// rebuilt only from the last valid registry bank; uncommitted extents are reusable.
class RepositoryProjectInstaller final : public IProjectInstaller,
                                         public IStorageInspector {
 public:
  RepositoryProjectInstaller(IPackageSource& source, IImageVerifier& verifier,
                             IProjectRepository& projects,
                             IProjectRegistryWriter& registry,
                             IProjectImageStore& images) noexcept;

  OperationResult install(const PackageManifest& package) override;
  OperationResult update(const PackageManifest& package) override;
  // Reinstall an exact trusted release from a verified backup stream, even
  // when the registry already names the same version and digest.
  OperationResult restore(const PackageManifest& package);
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
