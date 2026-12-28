#include "esp_partition_project_registry.hpp"
#include "registry_bank_codec.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <utility>
#include "esp_heap_caps.h"

namespace amir::boot_hub {
namespace {
using registry_bank_codec::Bank;
using registry_bank_codec::kBankSize;
using registry_bank_codec::kEraseBlockSize;
using registry_bank_codec::kMaxProjects;
constexpr std::uint8_t kPoolSubtype=0x40;
constexpr char kPoolLabel[]="project_pool";

bool partitionErased(const esp_partition_t* partition) {
 std::array<std::uint8_t,256> chunk{};
 for(std::size_t offset=0;offset<kBankSize*2U;offset+=chunk.size()) {
  if(esp_partition_read(partition,offset,chunk.data(),chunk.size())!=ESP_OK)
   return false;
  if(!std::all_of(chunk.begin(),chunk.end(),
      [](std::uint8_t value){return value==0xFFU;})) return false;
 }
 return true;
}
}
EspPartitionProjectRegistry::EspPartitionProjectRegistry(const esp_partition_t*p) noexcept:partition_(p){
 if(!p||p->type!=ESP_PARTITION_TYPE_DATA||p->subtype!=kPoolSubtype||
    std::strcmp(p->label,kPoolLabel)!=0||p->address%kEraseBlockSize||p->size<kBankSize*2U) return;
 ready_=true;
 if(!load()) {
  projects_.clear();sequence_=0;active_bank_=-1;
  // Only a genuinely erased pool may be initialized as an empty registry.
  // Non-erased data with no valid bank is corruption, not an empty install base.
  if(!partitionErased(partition_)) ready_=false;
 }
}
bool EspPartitionProjectRegistry::load(){
 auto* candidate=static_cast<Bank*>(heap_caps_malloc(sizeof(Bank),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 if(!candidate) return false;
 bool found=false; std::uint32_t best_sequence=0; std::vector<InstalledProject> best_projects;
 for(int bank=0;bank<2;++bank){
  if(esp_partition_read(partition_,static_cast<std::size_t>(bank)*kBankSize,
       candidate,sizeof(Bank))!=ESP_OK) continue;
  std::vector<InstalledProject> items;
  if(!registry_bank_codec::decode(*candidate,items,partition_->size)) continue;
  if(!found||static_cast<std::int32_t>(candidate->sequence-best_sequence)>0){
   found=true;best_sequence=candidate->sequence;best_projects=std::move(items);active_bank_=bank;
  }
 }
 heap_caps_free(candidate);
 if(found){sequence_=best_sequence;projects_=std::move(best_projects);}
 return found;
}
bool EspPartitionProjectRegistry::validProject(const InstalledProject&p) const noexcept{
 if(!partition_) return false;
 std::vector<InstalledProject> single{p};
 Bank ignored{};
 return registry_bank_codec::encode(single,sequence_,partition_->size,ignored);
}
bool EspPartitionProjectRegistry::persist(){
 if(!ready_||projects_.size()>kMaxProjects) return false;
 auto* image=static_cast<Bank*>(heap_caps_malloc(sizeof(Bank),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 if(!image) return false;
 if(!registry_bank_codec::encode(projects_,sequence_+1U,partition_->size,*image)){
  heap_caps_free(image);return false;
 }
 const int target=active_bank_==0?1:0;
 const std::size_t offset=static_cast<std::size_t>(target)*kBankSize;
 bool written=esp_partition_erase_range(partition_,offset,kBankSize)==ESP_OK&&
              esp_partition_write(partition_,offset,image,sizeof(Bank))==ESP_OK;
 // Keep the expected bank intact and compare flash read-back in small chunks.
 // This provides byte-for-byte verification without allocating a second 32 KiB
 // internal-RAM bank buffer.
 std::array<std::uint8_t,256> readback{};
 for(std::size_t checked_offset=0;written&&checked_offset<sizeof(Bank);
     checked_offset+=readback.size()) {
  const std::size_t count=std::min(readback.size(),sizeof(Bank)-checked_offset);
  written=esp_partition_read(partition_,offset+checked_offset,
                             readback.data(),count)==ESP_OK&&
          std::memcmp(readback.data(),
                      reinterpret_cast<const std::uint8_t*>(image)+checked_offset,
                      count)==0;
 }
 std::vector<InstalledProject> checked;
 if(written) written=registry_bank_codec::decode(*image,checked,partition_->size);
 if(written){active_bank_=target;sequence_=image->sequence;}
 heap_caps_free(image);
 return written;
}
bool EspPartitionProjectRegistry::list(std::vector<InstalledProject>&out)const{
 if(!ready_) return false;
 out=projects_;
 return true;
}
bool EspPartitionProjectRegistry::find(std::string_view id,InstalledProject&out)const{
 if(!ready_)return false;
 for(const auto&p:projects_)if(p.identity.id==id){out=p;return true;}
 return false;
}
OperationResult EspPartitionProjectRegistry::add(const InstalledProject&p){
 if(!ready_)return {OperationCode::StorageUnavailable,"project registry unavailable"};
 if(!validProject(p))return {OperationCode::InvalidPackage,"project registry record is invalid"};
 if(projects_.size()>=kMaxProjects)return {OperationCode::InsufficientSpace,"registry record capacity reached"};
 if(std::any_of(projects_.begin(),projects_.end(),[&](const auto&x){return x.identity.id==p.identity.id;}))
  return {OperationCode::AlreadyExists,"project already registered"};
 projects_.push_back(p);if(!persist()){projects_.pop_back();return {OperationCode::StorageUnavailable,"registry commit failed"};}
 return {OperationCode::Ok,"project registered"};
}
OperationResult EspPartitionProjectRegistry::replace(const InstalledProject&p){
 if(!ready_)return {OperationCode::StorageUnavailable,"project registry unavailable"};
 if(!validProject(p))return {OperationCode::InvalidPackage,"project registry record is invalid"};
 for(auto&old:projects_)if(old.identity.id==p.identity.id){
  auto previous=old;old=p;if(!persist()){old=std::move(previous);return {OperationCode::StorageUnavailable,"registry commit failed"};}
  return {OperationCode::Ok,"project record replaced"};
 }
 return {OperationCode::NotFound,"project not registered"};
}
OperationResult EspPartitionProjectRegistry::remove(std::string_view id){
 if(!ready_)return {OperationCode::StorageUnavailable,"project registry unavailable"};
 auto it=std::find_if(projects_.begin(),projects_.end(),[&](const auto&p){return p.identity.id==id;});
 if(it==projects_.end())return {OperationCode::NotFound,"project not registered"};
 const auto index=static_cast<std::size_t>(it-projects_.begin());auto previous=*it;
 projects_.erase(it);if(!persist()){projects_.insert(projects_.begin()+index,std::move(previous));return {OperationCode::StorageUnavailable,"registry commit failed"};}
 return {OperationCode::Ok,"project unregistered"};
}
}
