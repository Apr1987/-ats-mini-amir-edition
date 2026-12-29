#include "project_extent_allocator.hpp"
#include <cassert>
#include <iostream>
using amir::boot_hub::ProjectExtentAllocator;
int main(){
 ProjectExtentAllocator a(1024U*1024U,64U*1024U); assert(a.valid());
 assert(a.freeBytes()==960U*1024U);
 std::uint32_t x=0,xl=0,y=0,yl=0,z=0,zl=0;
 assert(a.reserve("x",5000,x,xl)&&x==65536&&xl==8192);
 assert(a.reserve("y",8192,y,yl)&&y==x+xl);
 assert(a.reserve("z",12289,z,zl)&&zl==16384);
 assert(a.owns(x,xl)&&!a.owns(x,4096));
 ProjectExtentAllocator recovered(1024U*1024U,64U*1024U);
 assert(recovered.restore("x",x,xl));
 assert(recovered.restore("y",y,yl));
 assert(recovered.restore("z",z,zl));
 assert(!recovered.restore("overlap",x+4096,4096));
 assert(recovered.usedBytes()==a.usedBytes());
 assert(a.release("y")&&!a.release("y"));
 assert(a.reserve("reuse",8192,y,yl)&&y==x+xl);
 assert(a.release("x")&&a.release("reuse")&&a.release("z"));
 assert(a.usedBytes()==0&&a.freeBytes()==960U*1024U);
 assert(a.largestFreeExtent()==960U*1024U);
 // Simulate power loss after bytes were staged but before the registry bank
 // committed the new project. A fresh allocator is rebuilt only from durable
 // registry entries: the committed extent stays reserved and the orphaned
 // staging extent becomes safely reusable without an erase-time journal.
 {
  ProjectExtentAllocator before_reset(1024U*1024U,64U*1024U);
  std::uint32_t committed=0, committed_len=0, orphan=0, orphan_len=0;
  assert(before_reset.reserve("committed",8192,committed,committed_len));
  assert(before_reset.reserve("uncommitted-stage",16384,orphan,orphan_len));
  ProjectExtentAllocator after_reset(1024U*1024U,64U*1024U);
  assert(after_reset.restore("committed",committed,committed_len));
  assert(!after_reset.owns(orphan,orphan_len));
  std::uint32_t reused=0,reused_len=0;
  assert(after_reset.reserve("retry-after-reset",16384,reused,reused_len));
  assert(reused==orphan && reused_len==orphan_len);
  assert(after_reset.owns(committed,committed_len));
  assert(!after_reset.restore("overlapping-registry-entry",committed,committed_len));
 }
 // Update commit reached flash, but power failed before old-image release.
 // Recovery selects the new registry generation and reclaims the old extent.
 {
  ProjectExtentAllocator before_reset(1024U*1024U,64U*1024U);
  std::uint32_t old_offset=0,old_length=0,new_offset=0,new_length=0;
  assert(before_reset.reserve("radio-v1",8192,old_offset,old_length));
  assert(before_reset.reserve("radio-v2",16384,new_offset,new_length));
  ProjectExtentAllocator after_reset(1024U*1024U,64U*1024U);
  assert(after_reset.restore("radio-v2",new_offset,new_length));
  assert(!after_reset.owns(old_offset,old_length));
  std::uint32_t reuse_offset=0,reuse_length=0;
  assert(after_reset.reserve("next-stage",8192,reuse_offset,reuse_length));
  assert(reuse_offset==old_offset);
 }
 // Uninstall commit reached flash, but power failed before extent release.
 // An empty recovered registry makes the former image extent reusable.
 {
  ProjectExtentAllocator before_reset(1024U*1024U,64U*1024U);
  std::uint32_t removed_offset=0,removed_length=0;
  assert(before_reset.reserve("removed-project",8192,removed_offset,removed_length));
  ProjectExtentAllocator after_reset(1024U*1024U,64U*1024U);
  std::uint32_t reuse_offset=0,reuse_length=0;
  assert(after_reset.reserve("post-uninstall",8192,reuse_offset,reuse_length));
  assert(reuse_offset==removed_offset && reuse_length==removed_length);
 }
 ProjectExtentAllocator small(8192,4096); assert(small.valid());
 assert(!small.reserve("big",8193,x,xl));
 ProjectExtentAllocator bad(8192,4096,3000); assert(!bad.valid());

 // Boundary and malformed-registry matrix: reject zero-sized, duplicate,
 // unaligned, out-of-range, overlapping and overflow-shaped extents without
 // corrupting the allocator's free-space accounting.
 {
  ProjectExtentAllocator edge(65536U,8192U,4096U);
  assert(edge.valid());
  std::uint32_t offset=99U,length=99U;
  assert(!edge.reserve("",4096U,offset,length) && offset==0U && length==0U);
  assert(!edge.reserve("zero",0U,offset,length));
  assert(edge.reserve("one",1U,offset,length));
  assert(offset==8192U && length==4096U);
  assert(!edge.reserve("one",4096U,offset,length));
  assert(!edge.restore("zero-length",12288U,0U));
  assert(!edge.restore("unaligned-offset",12289U,4096U));
  assert(!edge.restore("unaligned-length",12288U,4097U));
  assert(!edge.restore("below-reserved",4096U,4096U));
  assert(!edge.restore("past-end",61440U,8192U));
  assert(!edge.restore("uint32-overflow",0xFFFFF000U,8192U));
  assert(!edge.restore("overlap-existing",8192U,4096U));
  assert(edge.usedBytes()==4096U && edge.freeBytes()==53248U);
  assert(edge.release("one"));
  assert(edge.freeBytes()==57344U && edge.largestFreeExtent()==57344U);
 }
 // Fragmented restoration and release must preserve sorted, non-overlapping
 // free extents and coalesce all adjacent ranges back into one extent.
 {
  ProjectExtentAllocator fragmented(65536U,0U,4096U);
  assert(fragmented.valid());
  assert(fragmented.restore("middle",16384U,8192U));
  assert(fragmented.restore("tail",49152U,8192U));
  assert(fragmented.restore("head",0U,8192U));
  assert(fragmented.freeBytes()==40960U);
  assert(fragmented.release("middle"));
  assert(fragmented.release("head"));
  assert(fragmented.release("tail"));
  assert(fragmented.usedBytes()==0U);
  assert(fragmented.freeBytes()==65536U);
  assert(fragmented.largestFreeExtent()==65536U);
  std::uint32_t whole=0,whole_length=0;
  assert(fragmented.reserve("whole",65536U,whole,whole_length));
  assert(whole==0U && whole_length==65536U);
 }
 std::cout<<"BOOT HUB extent allocator tests passed\n";
}
