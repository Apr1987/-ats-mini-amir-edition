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
 allocator_=ProjectExtentAllocator(p->size,reserved,kErase); partition_valid_=allocator_.valid();
}
bool EspPartitionProjectImageStore::restoreFromRegistry(const IProjectRepository& registry) {
 if(!partition_valid_||!partition_) return false;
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
 if(!ready_) return {OperationCode::StorageUnavailable,"project image store unavailable"};
 if(image.size()<4U||(image.size()&3U)!=0U)
  return {OperationCode::InvalidPackage,"project image size must be word-aligned"};
 if(!allocator_.allocationLengthAt(offset,length)||image.size()>length)
  return {OperationCode::InvalidPackage,"write is outside a reserved extent"};
 if(esp_partition_erase_range(partition_,offset,length)!=ESP_OK)
  return {OperationCode::StorageUnavailable,"flash erase failed"};
 auto* chunk=static_cast<std::uint8_t*>(heap_caps_malloc(1024U,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 if(!chunk) return {OperationCode::StorageUnavailable,"internal write buffer unavailable"};
 std::size_t consumed=0;
 std::uint32_t flash_offset=offset;
 while(consumed<image.size()) {
  const std::size_t count=std::min<std::size_t>(1024U,image.size()-consumed);
  const std::size_t write_count=(count+3U)&~static_cast<std::size_t>(3U);
  std::memset(chunk,0xFF,write_count);
  std::memcpy(chunk,image.data()+consumed,count);
  if(esp_partition_write(partition_,flash_offset,chunk,write_count)!=ESP_OK) {
   heap_caps_free(chunk);
   return {OperationCode::StorageUnavailable,"flash write failed"};
  }
  // Verify the complete aligned flash write, including erased padding, before
  // advancing to the next aligned address.
  if(esp_partition_read(partition_,flash_offset,chunk,write_count)!=ESP_OK ||
     std::memcmp(chunk,image.data()+consumed,count)!=0 ||
     !std::all_of(chunk+count,chunk+write_count,
                  [](std::uint8_t value){ return value==0xFFU; })) {
   heap_caps_free(chunk);
   return {OperationCode::VerificationFailed,"flash read-back verification failed"};
  }
  consumed+=count;
  flash_offset+=static_cast<std::uint32_t>(write_count);
 }
 heap_caps_free(chunk);
 return {OperationCode::Ok,"image written to project_pool"};
}
OperationResult EspPartitionProjectImageStore::beginWrite(
 std::uint32_t offset,std::uint32_t image_size) {
 std::uint32_t length=0;
 if(!ready_||stream_active_)
  return {OperationCode::StorageUnavailable,"project image stream unavailable"};
 if(image_size<4U||(image_size&3U)!=0U)
  return {OperationCode::InvalidPackage,"project image size must be word-aligned"};
 if(!allocator_.allocationLengthAt(offset,length)||image_size>length||
    offset%4U!=0U)
  return {OperationCode::InvalidPackage,"stream is outside an aligned reserved extent"};
 if(esp_partition_erase_range(partition_,offset,length)!=ESP_OK)
  return {OperationCode::StorageUnavailable,"flash erase failed"};
 stream_start_=offset; stream_expected_=image_size; stream_written_=0;
 stream_flushed_=0; stream_tail_.fill(0xFFU); stream_tail_size_=0;
 stream_active_=true;
 return {OperationCode::Ok,"streaming flash write started"};
}
OperationResult EspPartitionProjectImageStore::writeChunk(
 std::uint32_t offset,const std::uint8_t* bytes,std::size_t size) {
 if(!stream_active_||bytes==nullptr||size==0U||size>1024U||
    stream_written_>stream_expected_||
    offset!=stream_start_+stream_written_||
    size>static_cast<std::size_t>(stream_expected_-stream_written_)) {
  // A malformed chunk invalidates the transaction. Do not leave an active
  // stream that a caller could accidentally continue after an ordering error.
  abortWrite();
  return {OperationCode::InvalidPackage,"invalid or out-of-order flash chunk"};
 }

 // ESP partition writes require word-aligned offsets and lengths. Network
 // transports may split a package at arbitrary byte boundaries, so retain
 // up to three tail bytes and coalesce them with the next chunk.
 auto writeAligned = [this](std::uint32_t target, const std::uint8_t* data,
                            std::size_t count) -> bool {
  if ((target & 3U) != 0U || (count & 3U) != 0U || count == 0U ||
      count > 1024U) return false;
  if (esp_partition_write(partition_,target,data,count)!=ESP_OK) return false;
  // Verify in bounded sub-chunks instead of placing a full 1 KiB buffer
  // on the writeChunk call stack.
  std::array<std::uint8_t,128> readback{};
  for (std::size_t verified = 0; verified < count; verified += readback.size()) {
   const std::size_t part = std::min(readback.size(), count - verified);
   if (esp_partition_read(partition_,target + static_cast<std::uint32_t>(verified),
                          readback.data(),part)!=ESP_OK ||
       std::memcmp(readback.data(),data+verified,part)!=0) return false;
  }
  return true;
 };

 std::size_t consumed=0;
 if(stream_tail_size_!=0U) {
  while(stream_tail_size_<4U && consumed<size) {
   stream_tail_[stream_tail_size_++]=bytes[consumed++];
  }
  if(stream_tail_size_==4U) {
   if(!writeAligned(stream_start_+stream_flushed_,stream_tail_.data(),4U)) {
    abortWrite();
    return {OperationCode::StorageUnavailable,"flash tail coalescing write failed"};
   }
   stream_flushed_+=4U;
   stream_tail_.fill(0xFFU);
   stream_tail_size_=0U;
  }
 }

 const std::size_t remaining=size-consumed;
 const std::size_t aligned=remaining&~static_cast<std::size_t>(3U);
 if(aligned!=0U) {
  if(!writeAligned(stream_start_+stream_flushed_,bytes+consumed,aligned)) {
   abortWrite();
   return {OperationCode::StorageUnavailable,"flash aligned chunk write failed"};
  }
  stream_flushed_+=static_cast<std::uint32_t>(aligned);
  consumed+=aligned;
 }
 while(consumed<size) {
  stream_tail_[stream_tail_size_++]=bytes[consumed++];
 }
 stream_written_+=static_cast<std::uint32_t>(size);
 return {OperationCode::Ok,"flash chunk accepted and aligned bytes read back"};
}
OperationResult EspPartitionProjectImageStore::finishWrite() {
 if(!stream_active_||stream_written_!=stream_expected_) {
  abortWrite();
  return {OperationCode::InvalidPackage,"flash stream ended before declared image size"};
 }
 if(stream_tail_size_!=0U) {
  const std::uint8_t tail_size=stream_tail_size_;
  std::array<std::uint8_t,4> final_word{{0xFFU,0xFFU,0xFFU,0xFFU}};
  std::copy_n(stream_tail_.begin(),tail_size,final_word.begin());
  if (esp_partition_write(partition_,stream_start_+stream_flushed_,
                          final_word.data(),final_word.size())!=ESP_OK) {
   abortWrite();
   return {OperationCode::StorageUnavailable,"final flash word write failed"};
  }
  std::array<std::uint8_t,4> readback{};
  if (esp_partition_read(partition_,stream_start_+stream_flushed_,
                         readback.data(),readback.size())!=ESP_OK ||
      readback!=final_word) {
   abortWrite();
   return {OperationCode::VerificationFailed,"final flash word read-back failed"};
  }
 }
 stream_active_=false; stream_start_=0; stream_expected_=0; stream_written_=0;
 stream_flushed_=0; stream_tail_size_=0; stream_tail_.fill(0xFFU);
 return {OperationCode::Ok,"streamed image stored and read-back verified"};
}
void EspPartitionProjectImageStore::abortWrite() noexcept {
 stream_active_=false; stream_start_=0; stream_expected_=0; stream_written_=0;
 stream_flushed_=0; stream_tail_size_=0; stream_tail_.fill(0xFFU);
}
OperationResult EspPartitionProjectImageStore::readChunk(
 std::uint32_t allocation_offset,std::uint32_t image_offset,
 std::uint8_t* bytes,std::size_t size) {
 if(!ready_||partition_==nullptr||bytes==nullptr||size==0U||size>1024U)
  return {OperationCode::StorageUnavailable,"project image read-back unavailable"};
 std::uint32_t length=0;
 if(!allocator_.allocationLengthAt(allocation_offset,length)||
    image_offset>length||size>length-image_offset||
    allocation_offset>partition_->size||image_offset>partition_->size-allocation_offset||
    size>partition_->size-allocation_offset-image_offset)
  return {OperationCode::InvalidPackage,"read-back is outside a reserved image extent"};
 if(esp_partition_read(partition_,allocation_offset+image_offset,bytes,size)!=ESP_OK)
  return {OperationCode::StorageUnavailable,"project image flash read failed"};
 return {OperationCode::Ok,"project image read-back chunk loaded"};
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
