#pragma once

#include "project_services.hpp"
#include "repository_project_installer.hpp"
#include "esp_idf_project_command_worker.hpp"

#include <array>
#include <cstdint>

namespace amir::boot_hub {

// Bounded USB Serial/JTAG backup/restore transport. Export is read-only;
// restore is authorized only by an exact match to the currently trusted
// signed catalog and is committed through RepositoryProjectInstaller.
class UsbBackupService final : public IPackageSource {
 public:
  UsbBackupService(IProjectRepository& projects,
                   IProjectRegistryWriter& registry,
                   IProjectImageStore& images,
                   ICatalogProvider& catalog,
                   IImageVerifier& verifier,
                   EspIdfProjectCommandWorker& worker) noexcept
      : projects_(projects), registry_(registry), images_(images),
        catalog_(catalog), verifier_(verifier), worker_(worker),
        restore_installer_(*this, verifier_, projects_, registry_, images_) {}

  bool start() noexcept;
  OperationResult fetch(std::string_view uri,
                        std::vector<std::uint8_t>& image) override;
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult fetchChunks(std::string_view uri,
                              IPackageChunkSink& sink) override;

 private:
  static void taskEntry(void* context);
  void run() noexcept;
  bool readFrame(std::array<std::uint8_t, 1042>& frame,
                 std::size_t& frame_size) noexcept;
  void handleFrame(const std::uint8_t* frame, std::size_t size) noexcept;
  bool sendBackup(std::string_view project_id) noexcept;
  bool handleRestore(std::uint32_t total_size) noexcept;
  bool parseAndAuthorizeRestore(const std::uint8_t* metadata,
                                std::size_t metadata_size,
                                std::uint32_t total_size) noexcept;
  bool sendFrame(std::uint8_t kind, std::uint32_t sequence,
                 const std::uint8_t* payload, std::size_t size) noexcept;
  bool readExact(std::uint8_t* output, std::size_t size) noexcept;
  void sendError(std::uint32_t sequence, const char* message) noexcept;

  IProjectRepository& projects_;
  IProjectRegistryWriter& registry_;
  IProjectImageStore& images_;
  ICatalogProvider& catalog_;
  IImageVerifier& verifier_;
  EspIdfProjectCommandWorker& worker_;
  RepositoryProjectInstaller restore_installer_;

  bool started_ = false;
  bool restore_active_ = false;
  std::uint32_t restore_expected_size_ = 0;
  std::uint32_t restore_total_size_ = 0;
  std::uint32_t restore_next_sequence_ = 1;
  std::uint32_t restore_commit_sequence_ = 0;
  std::uint32_t restore_envelope_bytes_ = 0;
  PackageManifest restore_manifest_{};
  std::array<std::uint8_t, 1024> restore_pending_image_{};
  std::array<std::uint8_t, 4108> restore_metadata_{};
  std::array<std::uint8_t, 1042> frame_buffer_{};
  std::array<std::uint8_t, 1042> tx_buffer_{};
  std::size_t restore_pending_size_ = 0;
};

}  // namespace amir::boot_hub
