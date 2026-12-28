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
 ProjectExtentAllocator small(8192,4096); assert(small.valid());
 assert(!small.reserve("big",8193,x,xl));
 ProjectExtentAllocator bad(8192,4096,3000); assert(!bad.valid());
 std::cout<<"BOOT HUB extent allocator tests passed\n";
}
