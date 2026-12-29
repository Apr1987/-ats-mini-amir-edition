#pragma once
#include "project_extent_allocator.hpp"
#include <array>
#include "repository_project_installer.hpp"
#include "esp_partition.h"
namespace amir::boot_hub {
// Flash image adapter. Extent ownership is reconstructed from the durable registry on startup.
class EspPartitionProjectImageStore final : public IProjectImageStore,
                                          public IStorageInspector {
 public:
  explicit EspPartitionProjectImageStore(const esp_partition_t* partition,
      std::uint32_t reserved_prefix_bytes=64U*1024U) noexcept;
  bool ready() const noexcept { return ready_; }
  bool restoreFromRegistry(const IProjectRepository& registry);
  OperationResult reserve(std::string_view id,std::uint32_t size,
      std::uint32_t& offset,std::uint32_t& length) override;
  OperationResult write(std::uint32_t offset,const std::vector<std::uint8_t>& image) override;
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult beginWrite(std::uint32_t offset, std::uint32_t image_size) override;
  OperationResult writeChunk(std::uint32_t offset, const std::uint8_t* bytes,
                             std::size_t size) override;
  OperationResult finishWrite() override;
  void abortWrite() noexcept override;
  bool supportsReadbackVerification() const noexcept override { return true; }
  OperationResult readChunk(std::uint32_t allocation_offset, std::uint32_t image_offset,
                            std::uint8_t* bytes,
                            std::size_t size) override;
  OperationResult release(std::string_view id) override;
  bool snapshot(StorageSnapshot& output) const override;
 private:
  const esp_partition_t* partition_=nullptr;
  ProjectExtentAllocator allocator_{0,0};
  bool partition_valid_=false;
  bool ready_=false;
  std::uint32_t reserved_prefix_bytes_=64U*1024U;
  std::uint32_t stream_start_=0;
  std::uint32_t stream_expected_=0;
  std::uint32_t stream_written_=0;
  std::uint32_t stream_flushed_=0;
  std::array<std::uint8_t, 4> stream_tail_{};
  std::uint8_t stream_tail_size_=0;
  bool stream_active_=false;
};
}
