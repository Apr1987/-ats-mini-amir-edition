#include "esp_idf_catalog_sequence_store.hpp"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace amir::boot_hub {
namespace {
constexpr char kPartition[] = "nvs";
constexpr char kNamespace[] = "amir_catalog";
constexpr char kKey[] = "accepted";
constexpr std::size_t kBytes = 52U;
constexpr std::uint32_t kVersion = 1U;
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept {
  std::uint32_t crc=0xFFFFFFFFU;
  for(std::size_t i=0;i<size;++i){crc^=data[i];for(unsigned b=0;b<8U;++b){
    const std::uint32_t mask=0U-(crc&1U);crc=(crc>>1U)^(0xEDB88320U&mask);}}
  return ~crc;
}
void put32(std::array<std::uint8_t,kBytes>& b,std::size_t o,std::uint32_t v) noexcept {
  for(unsigned i=0;i<4U;++i)b[o+i]=static_cast<std::uint8_t>(v>>(i*8U));
}
void put64(std::array<std::uint8_t,kBytes>& b,std::size_t o,std::uint64_t v) noexcept {
  for(unsigned i=0;i<8U;++i)b[o+i]=static_cast<std::uint8_t>(v>>(i*8U));
}
std::uint32_t get32(const std::array<std::uint8_t,kBytes>& b,std::size_t o) noexcept {
  std::uint32_t v=0;for(unsigned i=0;i<4U;++i)v|=static_cast<std::uint32_t>(b[o+i])<<(i*8U);return v;
}
std::uint64_t get64(const std::array<std::uint8_t,kBytes>& b,std::size_t o) noexcept {
  std::uint64_t v=0;for(unsigned i=0;i<8U;++i)v|=static_cast<std::uint64_t>(b[o+i])<<(i*8U);return v;
}
std::array<std::uint8_t,kBytes> encode(const CatalogSequenceRecord& r) noexcept {
  std::array<std::uint8_t,kBytes> b{};b[0]='A';b[1]='C';b[2]='A';b[3]='T';
  put32(b,4U,kVersion);put64(b,8U,r.sequence);
  for(std::size_t i=0;i<32U;++i)b[16U+i]=r.document_sha256[i];
  put32(b,48U,crc32(b.data(),48U));return b;
}
bool decode(const std::array<std::uint8_t,kBytes>& b,CatalogSequenceRecord& r) noexcept {
  if(b[0]!='A'||b[1]!='C'||b[2]!='A'||b[3]!='T'||get32(b,4U)!=kVersion||
     get64(b,8U)==0U||get32(b,48U)!=crc32(b.data(),48U))return false;
  r.sequence=get64(b,8U);for(std::size_t i=0;i<32U;++i)r.document_sha256[i]=b[16U+i];return true;
}
}
bool EspIdfCatalogSequenceStore::initialize() noexcept {
  ready_=false;
  const esp_partition_t* p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
      ESP_PARTITION_SUBTYPE_DATA_NVS,kPartition);
  if(p==nullptr||p->size<0x5000U||std::strcmp(p->label,kPartition)!=0)return false;
  // Never erase/reformat on NVS errors: losing the accepted sequence fails closed.
  ready_=nvs_flash_init_partition(kPartition)==ESP_OK;
  return ready_;
}
CatalogSequenceStoreStatus EspIdfCatalogSequenceStore::accept(const CatalogSequenceRecord& c) {
  if(!ready_||c.sequence==0U)return CatalogSequenceStoreStatus::Unavailable;
  nvs_handle_t h=0;
  if(nvs_open_from_partition(kPartition,kNamespace,NVS_READWRITE,&h)!=ESP_OK)
    return CatalogSequenceStoreStatus::Unavailable;
  std::array<std::uint8_t,kBytes> old_bytes{};std::size_t old_size=0;
  const esp_err_t read=nvs_get_blob(h,kKey,nullptr,&old_size);
  if(read!=ESP_OK&&read!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return CatalogSequenceStoreStatus::CorruptState;}
  if(read==ESP_OK){
    CatalogSequenceRecord old{};
    if(old_size!=old_bytes.size()||nvs_get_blob(h,kKey,old_bytes.data(),&old_size)!=ESP_OK||
       !decode(old_bytes,old)){nvs_close(h);return CatalogSequenceStoreStatus::CorruptState;}
    if(c.sequence<old.sequence){nvs_close(h);return CatalogSequenceStoreStatus::RollbackRejected;}
    if(c.sequence==old.sequence){const bool same=c.document_sha256==old.document_sha256;nvs_close(h);
      return same?CatalogSequenceStoreStatus::AlreadyAccepted:CatalogSequenceStoreStatus::EquivocationRejected;}
  }
  const auto bytes=encode(c);
  const esp_err_t set=nvs_set_blob(h,kKey,bytes.data(),bytes.size());
  const esp_err_t commit=set==ESP_OK?nvs_commit(h):set;
  if(commit!=ESP_OK){nvs_close(h);return CatalogSequenceStoreStatus::Unavailable;}
  std::array<std::uint8_t,kBytes> verify{};std::size_t verify_size=verify.size();
  const esp_err_t check=nvs_get_blob(h,kKey,verify.data(),&verify_size);nvs_close(h);
  if(check!=ESP_OK||verify_size!=bytes.size()||verify!=bytes)return CatalogSequenceStoreStatus::Unavailable;
  return CatalogSequenceStoreStatus::Accepted;
}
}  // namespace amir::boot_hub
