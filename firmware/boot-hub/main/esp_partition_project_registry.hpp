#pragma once
#include "project_services.hpp"
#include "repository_project_installer.hpp"
#include "esp_partition.h"
namespace amir::boot_hub {
// Durable registry stored in the first 64 KiB of project_pool (two alternating
// 32 KiB banks). It also supplies the repository and installer writer ports.
class EspPartitionProjectRegistry final : public IProjectRepository,
                                          public IProjectRegistryWriter {
 public:
  explicit EspPartitionProjectRegistry(const esp_partition_t* partition) noexcept;
  bool ready() const noexcept { return ready_; }
  bool list(std::vector<InstalledProject>& output) const override;
  bool find(std::string_view id, InstalledProject& output) const override;
  OperationResult add(const InstalledProject& project) override;
  OperationResult replace(const InstalledProject& project) override;
  OperationResult remove(std::string_view id) override;
 private:
  enum class PersistStatus : std::uint8_t { Committed, NotCommitted, Indeterminate };
  bool load();
  PersistStatus persist();
  bool validProject(const InstalledProject& project) const noexcept;
  const esp_partition_t* partition_=nullptr;
  std::vector<InstalledProject> projects_;
  std::uint32_t sequence_=0;
  int active_bank_=-1;
  bool ready_=false;
};
}
