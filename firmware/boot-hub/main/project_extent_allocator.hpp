#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>
namespace amir::boot_hub {
class ProjectExtentAllocator final {
 public:
  ProjectExtentAllocator(std::uint32_t total_bytes, std::uint32_t reserved_prefix_bytes,
                         std::uint32_t erase_block_bytes = 4096);
  bool valid() const noexcept { return valid_; }
  bool reserve(std::string_view id, std::uint32_t requested_bytes,
               std::uint32_t& offset, std::uint32_t& allocated_bytes);
  bool release(std::string_view id);
  bool restore(std::string_view id,std::uint32_t offset,std::uint32_t length);
  bool owns(std::uint32_t offset, std::uint32_t length) const noexcept;
  bool allocationLengthAt(std::uint32_t offset, std::uint32_t& length) const noexcept;
  std::uint32_t totalBytes() const noexcept { return total_bytes_; }
  std::uint32_t reservedBytes() const noexcept { return reserved_bytes_; }
  std::uint32_t usedBytes() const noexcept { return used_bytes_; }
  std::uint32_t freeBytes() const noexcept;
  std::uint32_t largestFreeExtent() const noexcept;
  std::size_t allocationCount() const noexcept { return allocations_.size(); }
 private:
  struct Extent { std::uint32_t offset; std::uint32_t length; };
  static bool alignUp(std::uint32_t value, std::uint32_t alignment,
                      std::uint32_t& result) noexcept;
  void insertFreeExtent(Extent extent);
  std::uint32_t total_bytes_=0, reserved_bytes_=0, erase_block_bytes_=0, used_bytes_=0;
  bool valid_=false;
  std::vector<Extent> free_;
  std::map<std::string, Extent, std::less<>> allocations_;
};
}
