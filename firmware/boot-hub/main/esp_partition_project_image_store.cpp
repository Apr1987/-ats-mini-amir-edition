#include "esp_partition_project_image_store.hpp"
#include <cstring>
#include <algorithm>
#include "esp_heap_caps.h"
namespace amir::boot_hub {
namespace { constexpr std::uint8_t kSubtype=0x40; constexpr char kLabel[]="project_pool"; constexpr std::uint32_t kErase=4096; }
EspPartitionProjectImageStore::EspPartitionProjectImageStore(const esp_partition_t* p,
 std::uint32_t reserved) noexcept : partition_(p), reserved_prefix_bytes_(reserved) {
 if(!p||p->type!=ESP_PARTITION_TYPE_DATA||p->subtype!=kSubtype||
    std::strcmp(p->label,kLabel)!=0||p->address%kErase||p->size%kErase) return;
 allocator_=ProjectExtentAllocator(p->size,reserved,kErase); ready_=allocator_.valid();
}
bool EspPartitionProjectImageStore::restoreFromRegistry(const IProjectRepository& registry) {
 if(!ready_||!partition_) return false;
 allocator_=ProjectExtentAllocator(partition_->size,reserved_prefix_bytes_,kErase);
 if(!allocator_.valid()) { ready_=false; return false; }
 std::vector<InstalledProject> installed;
 if(!registry.list(installed)) { ready_=false; return false; }
 for(const auto& p:installed) {
  const std::string id=p.identity.id+":"+p.identity.version+":"+p.image_sha256;
  if(!allocator_.restore(id,p.storage_offset,p.storage_length)) { ready_=false; return false; }
 }
 ready_=true; return true;
}
OperationResult EspPartitionProjectImageStore::reserve(std::string_view id,std::uint32_t size,
 std::uint32_t& offset,std::uint32_t& length) {
 if(!ready_) return {OperationCode::StorageUnavailable,"project_pool partition unavailable"};
 if(!allocator_.reserve(id,size,offset,length))
  return {OperationCode::InsufficientSpace,"no contiguous flash extent available"};
 return {OperationCode::Ok,"extent reserved"};
}
OperationResult EspPartitionProjectImageStore::write(std::uint32_t offset,
 const std::vector<std::uint8_t>& image) {
 std::uint32_t length=0;
 if(!ready_||image.empty()) return {OperationCode::StorageUnavailable,"project image store unavailable"};
 if(!allocator_.allocationLengthAt(offset,length)||image.size()>length)
  return {OperationCode::InvalidPackage,"write is outside a reserved extent"};
 if(esp_partition_erase_range(partition_,offset,length)!=ESP_OK)
  return {OperationCode::StorageUnavailable,"flash erase failed"};
 auto* chunk=static_cast<std::uint8_t*>(heap_caps_malloc(1024U,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 if(!chunk) return {OperationCode::StorageUnavailable,"internal write buffer unavailable"};
 std::size_t written=0;
 while(written<image.size()) {
  const std::size_t count=std::min<std::size_t>(1024U,image.size()-written);
  const std::size_t write_count=(count+3U)&~static_cast<std::size_t>(3U);
  std::memset(chunk,0xFF,write_count);
  std::memcpy(chunk,image.data()+written,count);
  if(esp_partition_write(partition_,offset+written,chunk,write_count)!=ESP_OK) {
   heap_caps_free(chunk);
   return {OperationCode::StorageUnavailable,"flash write failed"};
  }
  // Do not publish a staged image until the physical flash contents have
  // been read back and match the bytes accepted by the package verifier.
  if(esp_partition_read(partition_,offset+written,chunk,count)!=ESP_OK ||
     std::memcmp(chunk,image.data()+written,count)!=0) {
   heap_caps_free(chunk);
   return {OperationCode::VerificationFailed,"flash read-back verification failed"};
  }
  written+=count;
 }
 heap_caps_free(chunk);
 return {OperationCode::Ok,"image written to project_pool"};
}
OperationResult EspPartitionProjectImageStore::beginWrite(
 std::uint32_t offset,std::uint32_t image_size) {
 std::uint32_t length=0;
 if(!ready_||stream_active_||image_size==0U)
  return {OperationCode::StorageUnavailable,"project image stream unavailable"};
 if(!allocator_.allocationLengthAt(offset,length)||image_size>length)
  return {OperationCode::InvalidPackage,"stream is outside a reserved extent"};
 if(esp_partition_erase_range(partition_,offset,length)!=ESP_OK)
  return {OperationCode::StorageUnavailable,"flash erase failed"};
 stream_start_=offset; stream_expected_=image_size; stream_written_=0; stream_active_=true;
 return {OperationCode::Ok,"streaming flash write started"};
}
OperationResult EspPartitionProjectImageStore::writeChunk(
 std::uint32_t offset,const std::uint8_t* bytes,std::size_t size) {
 if(!stream_active_||bytes==nullptr||size==0U||size>1024U||
    offset!=stream_start_+stream_written_||size>stream_expected_-stream_written_)
  return {OperationCode::InvalidPackage,"invalid or out-of-order flash chunk"};
 std::uint8_t buffer[1024];
 const std::size_t aligned=(size+3U)&~static_cast<std::size_t>(3U);
 std::memset(buffer,0xFF,aligned); std::memcpy(buffer,bytes,size);
 if(esp_partition_write(partition_,offset,buffer,aligned)!=ESP_OK) {
  stream_active_=false;
  return {OperationCode::StorageUnavailable,"flash chunk write failed"};
 }
 if(esp_partition_read(partition_,offset,buffer,size)!=ESP_OK||
    std::memcmp(buffer,bytes,size)!=0) {
  stream_active_=false;
  return {OperationCode::VerificationFailed,"flash chunk read-back failed"};
 }
 stream_written_+=static_cast<std::uint32_t>(size);
 return {OperationCode::Ok,"flash chunk written and read back"};
}
OperationResult EspPartitionProjectImageStore::finishWrite() {
 if(!stream_active_||stream_written_!=stream_expected_) {
  stream_active_=false;
  return {OperationCode::InvalidPackage,"flash stream ended before declared image size"};
 }
 stream_active_=false; stream_expected_=0; stream_written_=0;
 return {OperationCode::Ok,"streamed image stored and read-back verified"};
}
void EspPartitionProjectImageStore::abortWrite() noexcept {
 stream_active_=false; stream_start_=0; stream_expected_=0; stream_written_=0;
}
OperationResult EspPartitionProjectImageStore::release(std::string_view id) {
 if(!ready_) return {OperationCode::StorageUnavailable,"project_pool partition unavailable"};
 if(!allocator_.release(id)) return {OperationCode::NotFound,"allocation not found"};
 return {OperationCode::Ok,"extent released"};
}
bool EspPartitionProjectImageStore::snapshot(StorageSnapshot& out) const {
 out={}; if(!ready_) return false;
 out.total_bytes=allocator_.totalBytes(); out.reserved_bytes=allocator_.reservedBytes();
 out.used_bytes=allocator_.usedBytes(); out.free_bytes=allocator_.freeBytes();
 out.largest_free_extent=allocator_.largestFreeExtent();
 out.installed_project_count=allocator_.allocationCount(); return true;
}
}
