#pragma once
#include "project_extent_allocator.hpp"
#include "repository_project_installer.hpp"
#include "esp_partition.h"
namespace amir::boot_hub {
// Experimental adapter. Extent metadata is RAM-only until durable registry integration.
class EspPartitionProjectImageStore final : public IProjectImageStore {
 public:
  explicit EspPartitionProjectImageStore(const esp_partition_t* partition,
      std::uint32_t reserved_prefix_bytes=64U*1024U) noexcept;
  bool ready() const noexcept { return ready_; }
  bool restoreFromRegistry(const IProjectRepository& registry);
  OperationResult reserve(std::string_view id,std::uint32_t size,
      std::uint32_t& offset,std::uint32_t& length) override;
  OperationResult write(std::uint32_t offset,const std::vector<std::uint8_t>& image) override;
  OperationResult release(std::string_view id) override;
  bool snapshot(StorageSnapshot& output) const override;
 private:
  const esp_partition_t* partition_=nullptr;
  ProjectExtentAllocator allocator_{0,0};
  bool ready_=false;
  std::uint32_t reserved_prefix_bytes_=64U*1024U;
};
}
