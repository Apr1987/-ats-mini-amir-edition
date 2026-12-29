#pragma once

#include "project_services.hpp"
#include "repository_project_installer.hpp"
#include "esp_idf_project_command_worker.hpp"

#include <cstdint>

namespace amir::boot_hub {

// Bounded USB Serial/JTAG backup exporter. It never writes project flash.
// Restore frames are explicitly rejected until the trusted-catalog installer
// transaction is connected.
class UsbBackupService final {
 public:
  UsbBackupService(IProjectRepository& projects,
                   IProjectImageStore& images,
                   EspIdfProjectCommandWorker& worker) noexcept
      : projects_(projects), images_(images), worker_(worker) {}
  bool start() noexcept;

 private:
  static void taskEntry(void* context);
  void run() noexcept;
  void handleFrame(const std::uint8_t* frame, std::size_t size) noexcept;
  bool sendBackup(std::string_view project_id) noexcept;
  bool sendFrame(std::uint8_t kind, std::uint32_t sequence,
                 const std::uint8_t* payload, std::size_t size) noexcept;
  bool readExact(std::uint8_t* output, std::size_t size) noexcept;

  IProjectRepository& projects_;
  IProjectImageStore& images_;
  EspIdfProjectCommandWorker& worker_;
  bool started_ = false;
};

}  // namespace amir::boot_hub
