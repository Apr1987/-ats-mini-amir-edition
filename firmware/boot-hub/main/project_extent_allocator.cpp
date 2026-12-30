#include "project_extent_allocator.hpp"
#include <algorithm>
#include <limits>
namespace amir::boot_hub {
ProjectExtentAllocator::ProjectExtentAllocator(std::uint32_t total, std::uint32_t reserved,
 std::uint32_t erase) : total_bytes_(total), reserved_bytes_(reserved), erase_block_bytes_(erase) {
 if (!erase || !total || total%erase || reserved%erase || reserved>=total) return;
 valid_=true; free_.push_back({reserved,total-reserved});
}
bool ProjectExtentAllocator::alignUp(std::uint32_t value,std::uint32_t alignment,std::uint32_t& out) noexcept {
 if (!alignment) return false;
 const std::uint64_t n=(static_cast<std::uint64_t>(value)+alignment-1U)/alignment*alignment;
 if(n>std::numeric_limits<std::uint32_t>::max()) return false;
 out=static_cast<std::uint32_t>(n); return true;
}
bool ProjectExtentAllocator::reserve(std::string_view id,std::uint32_t requested,
 std::uint32_t& offset,std::uint32_t& length) {
 offset=length=0;
 if(!valid_||id.empty()||!requested||allocations_.find(id)!=allocations_.end()) return false;
 if(!alignUp(requested,erase_block_bytes_,length)) return false;
 std::size_t best=free_.size(); std::uint32_t waste=std::numeric_limits<std::uint32_t>::max();
 for(std::size_t i=0;i<free_.size();++i) if(free_[i].length>=length && free_[i].length-length<waste) {
  best=i; waste=free_[i].length-length;
 }
 if(best==free_.size()) { length=0; return false; }
 const Extent chosen{free_[best].offset,length};
 free_[best].offset+=length; free_[best].length-=length;
 if(!free_[best].length) free_.erase(free_.begin()+best);
 allocations_.emplace(std::string(id),chosen); used_bytes_+=length; offset=chosen.offset; return true;
}
bool ProjectExtentAllocator::restore(std::string_view id,std::uint32_t offset,std::uint32_t length) {
 if(!valid_||id.empty()||!length||offset<reserved_bytes_||
    offset%erase_block_bytes_||length%erase_block_bytes_||
    static_cast<std::uint64_t>(offset)+length>total_bytes_||
    allocations_.find(id)!=allocations_.end()) return false;
 for(std::size_t i=0;i<free_.size();++i) {
  const auto extent=free_[i];
  const std::uint64_t end=static_cast<std::uint64_t>(offset)+length;
  const std::uint64_t extent_end=static_cast<std::uint64_t>(extent.offset)+extent.length;
  if(offset<extent.offset||end>extent_end) continue;
  free_.erase(free_.begin()+i);
  if(offset>extent.offset) free_.push_back({extent.offset,offset-extent.offset});
  if(end<extent_end) free_.push_back({static_cast<std::uint32_t>(end),
                                      static_cast<std::uint32_t>(extent_end-end)});
  std::sort(free_.begin(),free_.end(),[](const Extent&a,const Extent&b){return a.offset<b.offset;});
  allocations_.emplace(std::string(id),Extent{offset,length});used_bytes_+=length;return true;
 }
 return false;
}
bool ProjectExtentAllocator::release(std::string_view id) {
 auto it=allocations_.find(id); if(it==allocations_.end()) return false;
 const Extent e=it->second; allocations_.erase(it); used_bytes_-=e.length; insertFreeExtent(e); return true;
}
bool ProjectExtentAllocator::owns(std::uint32_t offset,std::uint32_t length) const noexcept {
 for(const auto& item:allocations_) if(item.second.offset==offset&&item.second.length==length) return true;
 return false;
}
bool ProjectExtentAllocator::allocationLengthAt(std::uint32_t offset,std::uint32_t& length) const noexcept {
 for(const auto& item:allocations_) if(item.second.offset==offset) { length=item.second.length; return true; }
 length=0; return false;
}
void ProjectExtentAllocator::insertFreeExtent(Extent e) {
 free_.push_back(e);
 std::sort(free_.begin(),free_.end(),[](const Extent&a,const Extent&b){return a.offset<b.offset;});
 std::size_t n=0;
 for(const auto& x:free_) {
  if(n && free_[n-1].offset+free_[n-1].length==x.offset) free_[n-1].length+=x.length;
  else free_[n++]=x;
 }
 free_.resize(n);
}
std::uint32_t ProjectExtentAllocator::freeBytes() const noexcept {
 std::uint32_t n=0; for(const auto&e:free_) n+=e.length; return n;
}
std::uint32_t ProjectExtentAllocator::largestFreeExtent() const noexcept {
 std::uint32_t n=0; for(const auto&e:free_) n=std::max(n,e.length); return n;
}
}
