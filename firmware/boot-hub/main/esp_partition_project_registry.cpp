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
 if(partition==nullptr) return false;
 // Use a bounded 1 KiB scratch buffer rather than issuing tens of thousands
 // of 256-byte flash reads on a 16 MiB pool during first-boot detection.
 std::array<std::uint8_t,1024> chunk{};
 // An erased registry header alone does not prove that the pool is empty.
 // Image extents may survive a lost/corrupt registry bank. Scan the complete
 // partition before treating an invalid registry as a first-time installation.
 for(std::size_t offset=0;offset<partition->size;offset+=chunk.size()) {
  const std::size_t count=std::min(chunk.size(),
      static_cast<std::size_t>(partition->size)-offset);
  if(esp_partition_read(partition,offset,chunk.data(),count)!=ESP_OK)
   return false;
  if(!std::all_of(chunk.begin(),chunk.begin()+count,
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
 bool found=false; bool read_ok=true; bool conflicting_banks=false;
 std::uint32_t best_sequence=0; std::uint32_t best_crc=0;
 std::vector<InstalledProject> best_projects;
 for(int bank=0;bank<2;++bank){
  if(esp_partition_read(partition_,static_cast<std::size_t>(bank)*kBankSize,
       candidate,sizeof(Bank))!=ESP_OK) { read_ok=false; continue; }
  std::vector<InstalledProject> items;
  if(!registry_bank_codec::decode(*candidate,items,partition_->size)) continue;
  if(!found){
   found=true;best_sequence=candidate->sequence;best_crc=candidate->crc32;
   best_projects=std::move(items);active_bank_=bank;continue;
  }
  switch(registry_bank_codec::compareSequence(candidate->sequence,best_sequence)){
   case registry_bank_codec::SequenceOrder::FirstNewer:
    best_sequence=candidate->sequence;best_crc=candidate->crc32;
    best_projects=std::move(items);active_bank_=bank;break;
   case registry_bank_codec::SequenceOrder::SecondNewer:
    break;
   case registry_bank_codec::SequenceOrder::Equal:
    if(candidate->crc32!=best_crc) conflicting_banks=true;
    break;
   case registry_bank_codec::SequenceOrder::Ambiguous:
    conflicting_banks=true;break;
  }
 }
 heap_caps_free(candidate);
 if(conflicting_banks) return false;
 // A read error is not equivalent to an invalid bank. The unread bank could
 // contain a newer committed registry, so never rebuild extents from only one
 // readable copy. The constructor will keep the adapter unavailable.
 if(!read_ok) return false;
 if(found){sequence_=best_sequence;projects_=std::move(best_projects);}
 return found;
}
bool EspPartitionProjectRegistry::validProject(const InstalledProject&p) const noexcept{
 return partition_ && registry_bank_codec::isValidProject(p,partition_->size);
}
EspPartitionProjectRegistry::PersistStatus
EspPartitionProjectRegistry::persist() {
 if(!ready_||projects_.size()>kMaxProjects) return PersistStatus::NotCommitted;
 auto* image=static_cast<Bank*>(heap_caps_malloc(sizeof(Bank),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 if(!image) return PersistStatus::NotCommitted;
 if(!registry_bank_codec::encode(projects_,sequence_+1U,partition_->size,*image)){
  heap_caps_free(image);return PersistStatus::NotCommitted;
 }
 const int target=active_bank_==0?1:0;
 const std::size_t offset=static_cast<std::size_t>(target)*kBankSize;
 if(esp_partition_erase_range(partition_,offset,kBankSize)!=ESP_OK) {
  heap_caps_free(image);
  return PersistStatus::NotCommitted;
 }
 bool written=esp_partition_write(partition_,offset,image,sizeof(Bank))==ESP_OK;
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
 if(written) {
  active_bank_=target;
  sequence_=image->sequence;
  heap_caps_free(image);
  return PersistStatus::Committed;
 }

 // The write API or read-back may fail after some or all bytes reached flash.
 // Do not tell the installer it is safe to release the image extent until the
 // inactive bank has been erased and the complete bank verified blank.
 const bool erased=esp_partition_erase_range(partition_,offset,kBankSize)==ESP_OK;
 bool blank=erased;
 for(std::size_t checked_offset=0;blank&&checked_offset<kBankSize;
     checked_offset+=readback.size()) {
  const std::size_t count=std::min(readback.size(),
                                   static_cast<std::size_t>(kBankSize)-checked_offset);
  blank=esp_partition_read(partition_,offset+checked_offset,
                           readback.data(),count)==ESP_OK&&
        std::all_of(readback.begin(),readback.begin()+count,
                    [](std::uint8_t value){return value==0xFFU;});
 }
 heap_caps_free(image);
 if(blank) return PersistStatus::NotCommitted;

 // Either old or new bank might be selected after reset. Stop all further
 // writes in this boot; caller must retain both old and staged image extents.
 ready_=false;
 return PersistStatus::Indeterminate;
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
 projects_.push_back(p);
 const auto status=persist();
 if(status!=PersistStatus::Committed) {
  projects_.pop_back();
  return {status==PersistStatus::Indeterminate?OperationCode::CommitUncertain:
          OperationCode::StorageUnavailable,
          status==PersistStatus::Indeterminate?
          "Registry commit is indeterminate; staged image must be retained until reboot recovery.":
          "Registry commit failed; staged image was not published."};
 }
 return {OperationCode::Ok,"project registered"};
}
OperationResult EspPartitionProjectRegistry::replace(const InstalledProject&p){
 if(!ready_)return {OperationCode::StorageUnavailable,"project registry unavailable"};
 if(!validProject(p))return {OperationCode::InvalidPackage,"project registry record is invalid"};
 for(auto&old:projects_)if(old.identity.id==p.identity.id){
  auto previous=old;old=p;
  const auto status=persist();
  if(status!=PersistStatus::Committed) {
   old=std::move(previous);
   return {status==PersistStatus::Indeterminate?OperationCode::CommitUncertain:
           OperationCode::StorageUnavailable,
           status==PersistStatus::Indeterminate?
           "Registry update is indeterminate; both image extents must be retained until reboot recovery.":
           "Registry update failed; previous project remains published."};
  }
  return {OperationCode::Ok,"project record replaced"};
 }
 return {OperationCode::NotFound,"project not registered"};
}
OperationResult EspPartitionProjectRegistry::remove(std::string_view id){
 if(!ready_)return {OperationCode::StorageUnavailable,"project registry unavailable"};
 auto it=std::find_if(projects_.begin(),projects_.end(),[&](const auto&p){return p.identity.id==id;});
 if(it==projects_.end())return {OperationCode::NotFound,"project not registered"};
 const auto index=static_cast<std::size_t>(it-projects_.begin());auto previous=*it;
 projects_.erase(it);
 const auto status=persist();
 if(status!=PersistStatus::Committed) {
  projects_.insert(projects_.begin()+index,std::move(previous));
  return {status==PersistStatus::Indeterminate?OperationCode::CommitUncertain:
          OperationCode::StorageUnavailable,
          status==PersistStatus::Indeterminate?
          "Registry removal is indeterminate; image extent must be retained until reboot recovery.":
          "Registry removal failed; project remains published."};
 }
 return {OperationCode::Ok,"project unregistered"};
}
}
