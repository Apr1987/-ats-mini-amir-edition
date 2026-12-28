#include "esp_partition_project_registry.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
#include <utility>
#include "esp_heap_caps.h"
namespace amir::boot_hub {
namespace {
constexpr std::uint8_t kPoolSubtype=0x40;
constexpr char kPoolLabel[]="project_pool";
constexpr std::uint32_t kErase=4096, kBankSize=32U*1024U, kMaxProjects=128;
constexpr std::uint32_t kMagic=0x42524841U; // "AHRB" little-endian
constexpr std::uint16_t kVersion=1;
struct __attribute__((packed)) Record {
 char id[48]; char name[64]; char version[32]; char sha256[65];
 std::uint32_t image_size; std::uint32_t offset; std::uint32_t length;
 std::uint8_t state; std::uint8_t flags;
};
struct __attribute__((packed)) Bank {
 std::uint32_t magic; std::uint16_t version; std::uint16_t count;
 std::uint32_t sequence;
 Record records[kMaxProjects];
 std::uint32_t crc32;
};
static_assert(sizeof(Bank)<=kBankSize,"Registry bank exceeds reserved flash region");
std::uint32_t crc32(const std::uint8_t* data,std::size_t size) {
 std::uint32_t crc=0xFFFFFFFFU;
 for(std::size_t i=0;i<size;++i){crc^=data[i];for(unsigned b=0;b<8;++b)
  crc=(crc>>1U)^(0xEDB88320U & (0U-(crc&1U)));}
 return ~crc;
}
bool copyText(char* out,std::size_t capacity,const std::string& value) {
 if(value.size()>=capacity) return false;
 std::memset(out,0,capacity); std::memcpy(out,value.data(),value.size()); return true;
}
bool terminated(const char* value,std::size_t capacity) {
 return std::memchr(value,0,capacity)!=nullptr;
}
bool validSha256(const std::string& value) noexcept {
 if(value.size()!=64) return false;
 for(const char ch:value) {
  if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')||
       (ch>='A'&&ch<='F'))) return false;
 }
 return true;
}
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
bool decode(const Bank& bank,std::vector<InstalledProject>& output,std::uint32_t partition_size) {
 if(bank.magic!=kMagic||bank.version!=kVersion||bank.count>kMaxProjects) return false;
 const auto* bytes=reinterpret_cast<const std::uint8_t*>(&bank);
 const std::size_t crc_offset=offsetof(Bank,count);
 if(crc32(bytes+crc_offset,offsetof(Bank,crc32)-crc_offset)!=bank.crc32) return false;
 output.clear(); output.reserve(bank.count);
 for(std::size_t i=0;i<bank.count;++i){
  const auto&r=bank.records[i];
  if(!terminated(r.id,sizeof(r.id))||!terminated(r.name,sizeof(r.name))||
     !terminated(r.version,sizeof(r.version))||!terminated(r.sha256,sizeof(r.sha256))||
     r.id[0]==0||r.name[0]==0||r.version[0]==0||r.length==0||
     r.image_size==0||r.image_size>r.length||r.offset<64U*1024U||
     r.offset%kErase!=0||r.length%kErase!=0||(r.flags&~0x1FU)!=0||
     r.state>static_cast<std::uint8_t>(ProjectState::Invalid)||
     static_cast<std::uint64_t>(r.offset)+r.length>partition_size)
   return false;
  if(!validSha256(std::string(r.sha256,64))) return false;
  for(const auto& previous:output) {
   if(previous.identity.id==r.id) return false;
   const std::uint64_t a0=previous.storage_offset;
   const std::uint64_t a1=a0+previous.storage_length;
   const std::uint64_t b0=r.offset;
   const std::uint64_t b1=b0+r.length;
   if(a0<b1&&b0<a1) return false;
  }
  InstalledProject p; p.identity.id=r.id;p.identity.name=r.name;p.identity.version=r.version;
  p.image_sha256=r.sha256;p.image_size=r.image_size;p.storage_offset=r.offset;
  p.storage_length=r.length;p.compatible_board_mask=static_cast<std::uint8_t>((r.flags>>1U)&0x07U);
  p.image_verified=(r.flags&0x10U)!=0;
  p.state=static_cast<ProjectState>(r.state);
  p.is_default=(r.flags&1U)!=0; output.push_back(std::move(p));
 }
 return true;
}
}
EspPartitionProjectRegistry::EspPartitionProjectRegistry(const esp_partition_t*p) noexcept:partition_(p){
 if(!p||p->type!=ESP_PARTITION_TYPE_DATA||p->subtype!=kPoolSubtype||
    std::strcmp(p->label,kPoolLabel)!=0||p->address%kErase||p->size<kBankSize*2U) return;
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
  if(!decode(*candidate,items,partition_->size)) continue;
  if(!found||static_cast<std::int32_t>(candidate->sequence-best_sequence)>0){
   found=true;best_sequence=candidate->sequence;best_projects=std::move(items);active_bank_=bank;
  }
 }
 heap_caps_free(candidate);
 if(found){sequence_=best_sequence;projects_=std::move(best_projects);}
 return found;
}
bool EspPartitionProjectRegistry::validProject(const InstalledProject&p) const noexcept{
 return !p.identity.id.empty()&&p.identity.id.size()<48&&
  !p.identity.name.empty()&&p.identity.name.size()<64&&
  !p.identity.version.empty()&&p.identity.version.size()<32&&
  validSha256(p.image_sha256)&&p.image_size>0&&
  (p.compatible_board_mask&~0x07U)==0&&p.storage_length>0&&
  p.image_size<=p.storage_length&&p.storage_offset>=64U*1024U&&
  p.storage_offset%kErase==0&&p.storage_length%kErase==0&&
  static_cast<std::uint8_t>(p.state)<=static_cast<std::uint8_t>(ProjectState::Invalid)&&
  static_cast<std::uint64_t>(p.storage_offset)+p.storage_length<=partition_->size;
}
bool EspPartitionProjectRegistry::persist(){
 if(!ready_||projects_.size()>kMaxProjects) return false;
 // Reject an invalid registry snapshot before erasing the inactive flash bank.
 // Decode already enforces these invariants on boot; enforce them symmetrically
 // before commit so malformed state never consumes an erase cycle.
 for(std::size_t i=0;i<projects_.size();++i){
  const auto& current=projects_[i];
  if(!validProject(current)) return false;
  const std::uint64_t current_begin=current.storage_offset;
  const std::uint64_t current_end=current_begin+current.storage_length;
  for(std::size_t j=0;j<i;++j){
   const auto& previous=projects_[j];
   if(previous.identity.id==current.identity.id) return false;
   const std::uint64_t previous_begin=previous.storage_offset;
   const std::uint64_t previous_end=previous_begin+previous.storage_length;
   if(previous_begin<current_end&&current_begin<previous_end) return false;
  }
 }
 auto* image=static_cast<Bank*>(heap_caps_malloc(sizeof(Bank),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));

 if(!image) return false;
 std::memset(image,0,sizeof(Bank));image->magic=kMagic;image->version=kVersion;
 image->count=static_cast<std::uint16_t>(projects_.size());image->sequence=sequence_+1U;
 bool valid=true;
 for(std::size_t i=0;i<projects_.size();++i){
  const auto&p=projects_[i];if(!validProject(p)){valid=false;break;}
  auto&r=image->records[i];
  if(!copyText(r.id,sizeof(r.id),p.identity.id)||
     !copyText(r.name,sizeof(r.name),p.identity.name)||
     !copyText(r.version,sizeof(r.version),p.identity.version)||
     !copyText(r.sha256,sizeof(r.sha256),p.image_sha256)){valid=false;break;}
  r.image_size=p.image_size;r.offset=p.storage_offset;r.length=p.storage_length;
  r.state=static_cast<std::uint8_t>(p.state);
  r.flags=static_cast<std::uint8_t>((p.is_default?1U:0U)|
      ((p.compatible_board_mask&0x07U)<<1U)|
      (p.image_verified?0x10U:0U));
 }
 if(!valid){heap_caps_free(image);return false;}
 const auto* bytes=reinterpret_cast<const std::uint8_t*>(image);
 const std::size_t crc_offset=offsetof(Bank,count);
 image->crc32=crc32(bytes+crc_offset,offsetof(Bank,crc32)-crc_offset);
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
 if(written) written=decode(*image,checked,partition_->size);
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
