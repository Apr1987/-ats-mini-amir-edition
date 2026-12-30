#include "repository_project_installer.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace amir::boot_hub {
namespace {

OperationResult fail(OperationCode code, const char* message) {
  return {code, message};
}

bool validText(std::string_view value, std::size_t capacity) noexcept {
  return !value.empty() && value.size() < capacity &&
         value.find('\0') == std::string_view::npos;
}

bool validProjectId(std::string_view value) noexcept {
  if (value.size() < 2U || value.size() >= 32U || value.back() == '-') return false;
  for (std::size_t i = 0; i < value.size(); ++i) {
    const char ch = value[i];
    const bool alpha = ch >= 'a' && ch <= 'z';
    const bool digit = ch >= '0' && ch <= '9';
    if (!(alpha || digit || (ch == '-' && i != 0U))) return false;
  }
  return true;
}

bool validSha256(std::string_view digest) noexcept {
  if (digest.size() != 64) return false;
  for (const char ch : digest) {
    const bool digit = ch >= '0' && ch <= '9';
    const bool lower = ch >= 'a' && ch <= 'f';
    const bool upper = ch >= 'A' && ch <= 'F';
    if (!digit && !lower && !upper) return false;
  }
  return true;
}

bool validManifest(const PackageManifest& package) noexcept {
  return validProjectId(package.identity.id) &&
         validText(package.identity.name, 64U) &&
         validText(package.identity.version, 32U) &&
         package.image_size >= 4U &&
         package.image_size <= CatalogRepository::kMaxImageBytes &&
         (package.image_size & 3U) == 0U &&
         package.compatible_board_mask != 0 &&
         (package.compatible_board_mask & ~0x07U) == 0 &&
         validSha256(package.image_sha256) &&
         validText(package.package_uri, 1024U) &&
         CatalogRepository::validHttpsUrl(package.package_uri);
}

std::string makeAllocationId(const ProjectIdentity& identity,
                             std::string_view digest) {
  return identity.id + ":" + identity.version + ":" + std::string(digest);
}

}  // namespace

OperationResult IPackageSource::fetchChunks(std::string_view uri,
                                            IPackageChunkSink& sink) {
  std::vector<std::uint8_t> image;
  auto result = fetch(uri, image);
  if (!result.ok()) return result;
  constexpr std::size_t kChunkSize = 1024U;
  for (std::size_t offset = 0; offset < image.size(); offset += kChunkSize) {
    const auto count = std::min(kChunkSize, image.size() - offset);
    result = sink.consume(image.data() + offset, count);
    if (!result.ok()) return result;
  }
  return {OperationCode::Ok, "Package chunks delivered."};
}

RepositoryProjectInstaller::RepositoryProjectInstaller(
    IPackageSource& source, IImageVerifier& verifier,
    IProjectRepository& projects, IProjectRegistryWriter& registry,
    IProjectImageStore& images) noexcept
    : source_(source),
      verifier_(verifier),
      projects_(projects),
      registry_(registry),
      images_(images) {}

std::string RepositoryProjectInstaller::allocationId(
    const PackageManifest& package) {
  return makeAllocationId(package.identity, package.image_sha256);
}

OperationResult RepositoryProjectInstaller::stage(
    const PackageManifest& package, InstalledProject& staged,
    std::string& allocation_id) {
  allocation_id = allocationId(package);
  std::uint32_t offset = 0;
  std::uint32_t length = 0;
  auto result = images_.reserve(allocation_id, package.image_size, offset, length);
  if (!result.ok()) return result;
  if (length < package.image_size) {
    if (!images_.release(allocation_id).ok())
      return fail(OperationCode::StorageUnavailable,
                  "Reserved image extent is too small and could not be released.");
    return fail(OperationCode::StorageUnavailable,
                "Image store returned an extent smaller than the package.");
  }

  const bool streaming = source_.supportsStreaming() &&
      verifier_.supportsStreaming() && images_.supportsStreaming();
  if (streaming) {
    result = verifier_.begin(package);
    if (result.ok()) result = images_.beginWrite(offset, package.image_size);
    if (result.ok()) {
      class FlashAndHashSink final : public IPackageChunkSink {
       public:
        FlashAndHashSink(IImageVerifier& verifier, IProjectImageStore& images,
                         std::uint32_t base, std::uint32_t expected)
            : verifier_(verifier), images_(images), base_(base), expected_(expected) {}
        OperationResult consume(const std::uint8_t* bytes, std::size_t size) override {
          if (failed_.has_value()) return *failed_;
          if (bytes == nullptr || size == 0U || size > expected_ - received_) {
            failed_ = OperationResult{OperationCode::InvalidPackage,
                                      "Package stream exceeded its declared image size."};
            return *failed_;
          }
          auto result = verifier_.update(bytes, size);
          if (result.ok()) result = images_.writeChunk(base_ + received_, bytes, size);
          if (!result.ok()) failed_ = result;
          else received_ += static_cast<std::uint32_t>(size);
          return result;
        }
        std::uint32_t received() const noexcept { return received_; }
        const std::optional<OperationResult>& failure() const noexcept { return failed_; }
       private:
        IImageVerifier& verifier_;
        IProjectImageStore& images_;
        std::uint32_t base_;
        std::uint32_t expected_;
        std::uint32_t received_ = 0;
        std::optional<OperationResult> failed_;
      } sink(verifier_, images_, offset, package.image_size);
      result = source_.fetchChunks(package.package_uri, sink);
      if (result.ok() && sink.failure().has_value()) result = *sink.failure();
      if (result.ok() && sink.received() != package.image_size)
        result = fail(OperationCode::InvalidPackage,
                      "Downloaded image size does not match manifest.");
      if (result.ok()) result = verifier_.finish();
      if (result.ok()) result = images_.finishWrite();
    }
  } else {
    std::vector<std::uint8_t> image;
    result = source_.fetch(package.package_uri, image);
    if (result.ok() && image.size() != package.image_size)
      result = fail(OperationCode::InvalidPackage,
                    "Downloaded image size does not match manifest.");
    if (result.ok()) result = verifier_.verify(package, image);
    if (result.ok()) result = images_.write(offset, image);
  }

  // Verify the bytes that actually reached flash, not merely the network
  // buffer. This catches corruption between package hashing and registry
  // publication while keeping RAM bounded to one 1 KiB chunk.
  if (result.ok() && images_.supportsReadbackVerification()) {
    result = verifier_.begin(package);
    // Read back in smaller bounded chunks to reduce installer stack usage.
    std::array<std::uint8_t, 256U> readback{};
    std::uint32_t verified = 0U;
    while (result.ok() && verified < package.image_size) {
      const std::size_t count = std::min<std::size_t>(
          readback.size(), package.image_size - verified);
      result = images_.readChunk(offset, verified, readback.data(), count);
      if (result.ok()) result = verifier_.update(readback.data(), count);
      if (result.ok()) verified += static_cast<std::uint32_t>(count);
    }
    if (result.ok()) result = verifier_.finish();
  }

  if (!result.ok()) {
    // Close stateful adapters on every failure path. The read-back verifier
    // also uses begin/update/finish when the package source is non-streaming;
    // abort must therefore not be conditional on the network streaming path.
    // Both abort operations are idempotent for inactive adapters.
    verifier_.abort();
    images_.abortWrite();
    if (!images_.release(allocation_id).ok())
      return fail(OperationCode::StorageUnavailable,
                  "Package staging failed and its reserved extent could not be released.");
    return result;
  }

  staged = {};
  staged.identity = package.identity;
  staged.image_size = package.image_size;
  staged.image_sha256 = package.image_sha256;
  staged.storage_offset = offset;
  staged.storage_length = length;
  staged.compatible_board_mask = package.compatible_board_mask;
  staged.image_verified = true;
  staged.state = ProjectState::Installed;
  return {OperationCode::Ok, "Package staged and verified."};
}

OperationResult RepositoryProjectInstaller::install(
    const PackageManifest& package) {
  if (!validManifest(package))
    return fail(OperationCode::InvalidPackage,
                "Package manifest fields are invalid or exceed registry limits.");
  InstalledProject existing;
  if (projects_.find(package.identity.id, existing))
    return fail(OperationCode::AlreadyExists, "Project is already installed.");

  InstalledProject staged;
  std::string allocation_id;
  auto result = stage(package, staged, allocation_id);
  if (!result.ok()) return result;
  result = registry_.add(staged);
  if (!result.ok()) {
    // An indeterminate bank commit may already be durable. Retain the staged
    // extent so reboot can safely resolve either the old or new valid bank.
    if (result.code == OperationCode::CommitUncertain) return result;
    if (!images_.release(allocation_id).ok())
      return fail(OperationCode::StorageUnavailable,
                  "Registry install failed and its staged image extent could not be released.");
    return result;
  }
  return {OperationCode::Ok, "Project installed."};
}

OperationResult RepositoryProjectInstaller::update(
    const PackageManifest& package) {
  if (!validManifest(package))
    return fail(OperationCode::InvalidPackage,
                "Package manifest fields are invalid or exceed registry limits.");
  InstalledProject previous;
  if (!projects_.find(package.identity.id, previous))
    return fail(OperationCode::NotFound, "Installed project was not found.");

  if (previous.identity.version == package.identity.version) {
    if (previous.image_sha256 == package.image_sha256)
      return {OperationCode::Ok, "Project is already at this release."};
    return fail(OperationCode::InvalidPackage,
                "Image digest cannot change without a version change.");
  }

  InstalledProject staged;
  std::string new_allocation;
  auto result = stage(package, staged, new_allocation);
  if (!result.ok()) return result;
  result = registry_.replace(staged);
  if (!result.ok()) {
    // Keep both versions when the registry's durable state cannot be proven.
    if (result.code == OperationCode::CommitUncertain) return result;
    if (!images_.release(new_allocation).ok())
      return fail(OperationCode::StorageUnavailable,
                  "Registry update failed and its staged image extent could not be released.");
    return result;
  }

  const std::string old_allocation =
      makeAllocationId(previous.identity, previous.image_sha256);
  if (!images_.release(old_allocation).ok())
    return fail(OperationCode::StorageUnavailable,
                "Project update committed, but the previous image extent could not be released.");
  return {OperationCode::Ok, "Project updated."};
}

OperationResult RepositoryProjectInstaller::restore(
    const PackageManifest& package) {
  if (!validManifest(package))
    return fail(OperationCode::InvalidPackage,
                "Backup release manifest is invalid.");
  InstalledProject previous;
  const bool replacing = projects_.find(package.identity.id, previous);
  if (replacing && previous.identity.version == package.identity.version) {
    if (previous.image_sha256 != package.image_sha256)
      return fail(OperationCode::InvalidPackage,
                  "A project image digest cannot change without a version change.");
    return fail(OperationCode::AlreadyExists,
                "The exact trusted release is already installed; uninstall it before restoring the same release.");
  }

  InstalledProject staged;
  std::string new_allocation;
  auto result = stage(package, staged, new_allocation);
  if (!result.ok()) return result;

  result = replacing ? registry_.replace(staged) : registry_.add(staged);
  if (!result.ok()) {
    if (result.code == OperationCode::CommitUncertain) return result;
    if (!images_.release(new_allocation).ok())
      return fail(OperationCode::StorageUnavailable,
                  "Backup restore failed and its staged extent could not be released.");
    return result;
  }

  if (replacing) {
    const std::string old_allocation =
        makeAllocationId(previous.identity, previous.image_sha256);
    if (!images_.release(old_allocation).ok())
      return fail(OperationCode::StorageUnavailable,
                  "Backup restore committed, but the previous image extent could not be released.");
  }
  return {OperationCode::Ok, "Trusted backup release restored and verified."};
}

OperationResult RepositoryProjectInstaller::uninstall(
    std::string_view project_id) {
  InstalledProject previous;
  if (!projects_.find(project_id, previous))
    return fail(OperationCode::NotFound, "Installed project was not found.");
  auto result = registry_.remove(project_id);
  if (!result.ok()) return result;

  const std::string allocation =
      makeAllocationId(previous.identity, previous.image_sha256);
  if (!images_.release(allocation).ok())
    return fail(OperationCode::StorageUnavailable,
                "Project was unregistered, but its image extent could not be released.");
  return {OperationCode::Ok, "Project removed."};
}

bool RepositoryProjectInstaller::snapshot(StorageSnapshot& output) const {
  output = {};
  return images_.snapshot(output);
}

}  // namespace amir::boot_hub
