#pragma once
#include "../text_edge_context.hpp"
#include "../wide_picture_native_verify.hpp"
#include "native_code.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

// Experimental candidate-only behavior proof. Map association and grouping
// are deliberately outside this contract; callers must not move a group based
// on this result alone. Unseen Compass modes and dynamic context fail closed.
namespace compass_candidate {
struct Stamp {uint32_t node=0,vptr=0,callback=0,drawable=0,mode=0,flags=0,width=0,height=0,binding=0,angle=0,border=0,offset=0;};
template<class Read> bool code(uint32_t exe,uint32_t expectedFloor,Read& read) noexcept {
 using namespace compass_candidate_native;
 if(!exe||exe>UINT32_MAX-0x57f548||!expectedFloor)return false;uint32_t x=0;
 if(!read(exe+0x47f498,x)||x!=expectedFloor||!read(exe+0x57f548,x)||x!=0x42652ee0||
    !read(exe+0x4fa410,x)||x!=0x3b360b61||!read(exe+0x4ee510,x)||x!=0x3f000000)return false;
 return widepicture::matchesWideNativeRange(exe,CompassRva,CompassBytes,CompassRelocs,CompassCount,read)&&
        widepicture::matchesWideNativeRange(exe,QuadRva,QuadBytes,QuadRelocs,QuadCount,read)&&
        widepicture::matchesWideNativeRange(exe,FloorThunkRva,FloorThunkBytes,FloorThunkRelocs,FloorThunkCount,read);
}
template<class Read> bool capture(uint32_t node,uint32_t exe,const float parent[5],Read& read,Stamp& s) noexcept {
 s={};if(!parent||!node||node>UINT32_MAX-0xc3||!exe||exe>UINT32_MAX-0x538b78)return false;
 for(unsigned i=0;i<4;++i)if(!std::isfinite(parent[i]))return false;
 if(parent[2]<=0||parent[3]<=0)return false;
 uint32_t draw=0,callback=0,vptr=0,drawable=0,mode=0,flags=0,width=0,height=0,w=0,h=0,binding=0,angle=0,border=0,offset=0;
 if(!read(node,vptr)||vptr!=exe+0x538b10||!read(vptr+0x54,draw)||draw!=exe+0x42bc60||
    !read(vptr+0x68,callback)||callback!=exe+0x3d0230||!read(node+8,drawable)||!drawable||
    !read(node+0x8c,mode)||!read(node+0xc0,flags)||
    !read(node+0x98,width)||!read(node+0x9c,height))return false;
 std::memcpy(&w,parent+2,4);std::memcpy(&h,parent+3,4);
 const bool snap=(flags&0xffu)!=0,wrap=(flags&0xff00u)!=0;
 if(mode==1||mode==2){if(wrap||width!=w||height!=h)return false;flags=0;}
 else if(mode==3){
  // B420 tests snap and wrap as separate bytes (EXE:X608/X609). With snap
  // off the first draw is unchanged; wrap only enables native second-draw
  // selection, including the negative shift fallthrough to the other arm.
  if(snap||!read(node+0x88,binding)||!binding||binding>UINT32_MAX-3||!read(binding,angle)||
     !read(node+0x70,border)||!read(node+0xac,offset))return false;
  float textureWidth=0,textureHeight=0,heading=0;int32_t borderI=0,offsetI=0;
  std::memcpy(&textureWidth,&width,4);std::memcpy(&textureHeight,&height,4);std::memcpy(&heading,&angle,4);
  std::memcpy(&borderI,&border,4);std::memcpy(&offsetI,&offset,4);
  if(!std::isfinite(textureWidth)||!std::isfinite(textureHeight)||!std::isfinite(heading)||
     textureWidth<=0||textureWidth>16384||textureHeight<=0||textureHeight>16384||std::fabs(heading)>10000||
     parent[2]>textureWidth||parent[3]>textureHeight||borderI<0||float(borderI)>textureWidth||offsetI< -32768||offsetI>32768)return false;
  flags&=0xffffu;
 }else return false;
 s={node,vptr,callback,drawable,mode,flags,width,height,binding,angle,border,offset};return true;
}
template<class Read> bool recheck(const Stamp& s,uint32_t exe,const float parent[5],Read& read) noexcept {
 Stamp again;return capture(s.node,exe,parent,read,again)&&!std::memcmp(&s,&again,sizeof s);
}
template<class Read> bool prove(uint32_t node,uint32_t exe,uint32_t frame,const float parent[5],uint32_t expectedFloor,Read& read) noexcept {
 Stamp s;if(!capture(node,exe,parent,read,s)||!hudtextedge::inspectContext(frame,read,exe).clear||!code(exe,expectedFloor,read))return false;
 return recheck(s,exe,parent,read)&&hudtextedge::inspectContext(frame,read,exe).clear&&code(exe,expectedFloor,read);
}
}
