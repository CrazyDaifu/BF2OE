#pragma once
#include "effect_proof.hpp"
#include "../native_bar_geometry.hpp"
#include "../native_hud_rect.hpp"
#include "../tree_layout_bounds.hpp"

// EXPERIMENTAL: bounded same-call subtree validation only. A caller must
// separately prove Map association, candidate bounds, domain and placement.
// No mod names, textures, stored frame-to-frame receipts or writes are used.
namespace candidate_subtree {
enum class Failure {None,Input,Context,Code,Topology,Transform,Show,Effect,Picture,Bar,Compass,Changed,Limit};
struct Result {bool valid=false;Failure failure=Failure::Input;uint32_t node=0;unsigned visited=0,wrappers=0,shows=0,bars=0,compasses=0,pictureGeometryWitnesses=0;};
struct Node {uint32_t node,vptr,draw,sibling,child,callback,words[6];};
struct Picture {uint32_t node,values[5];};
struct Bar {uint32_t node;hudnative::BarGeometry geometry;};
struct Work {uint32_t node;unsigned depth;float parent[5];};
// Targets must be the current DLL's own Hud* stub addresses, supplied by the
// caller after its transaction reports installed. Untrusted targets are not a
// proof of ownership. Tests use explicit fixture targets only.
struct Hooks {uint32_t transformEntry=0,transformExit=0,splitEntry=0,splitExit=0,crtFloor=0;bool installed=false;};

template<size_t N,size_t R,class Read> bool patchedCode(uint32_t exe,uint32_t rva,const uint8_t (&data)[N],
 const uint16_t (&relocs)[R],unsigned count,uint32_t offA,uint32_t lenA,uint32_t targetA,
 uint32_t offB,uint32_t lenB,uint32_t targetB,Read& read) noexcept {
 if(!exe||!targetA||!targetB||count>R||offA>N||offB>N||lenA>N-offA||lenB>N-offB||lenA<5||lenB<5||rva>UINT32_MAX-(N-1)||exe>UINT32_MAX-(rva+N-1))return false;
 for(unsigned k=0;k<count;++k){const uint32_t q=relocs[k];if(q>N-4)return false;uint32_t preferred=0;
  for(unsigned b=0;b<4;++b)preferred|=uint32_t(data[q+b])<<(8*b);
  if(preferred<0x400000u||exe>UINT32_MAX-(preferred-0x400000u))return false;}
 auto patchByte=[&](uint32_t at,uint32_t off,uint32_t len,uint32_t target,uint8_t& out) noexcept {
  if(at<off||at>=off+len)return false;const uint32_t j=at-off;
  const uint32_t rel=target-(exe+rva+off+5);out=j==0?0xe9:j<5?uint8_t(rel>>(8*(j-1))):0x90;return true;
 };
 auto expected=[&](uint32_t at) noexcept {
  uint32_t word=0;for(unsigned j=0;j<4;++j){const uint32_t p=at+j;uint8_t x=data[p];
   for(unsigned k=0;k<count;++k){const uint32_t q=relocs[k];
    if(p>=q&&p<q+4){uint32_t preferred=0;for(unsigned b=0;b<4;++b)preferred|=uint32_t(data[q+b])<<(8*b);
     x=uint8_t((exe+preferred-0x400000u)>>(8*(p-q)));break;}}
   if(!patchByte(p,offA,lenA,targetA,x))patchByte(p,offB,lenB,targetB,x);
   word|=uint32_t(x)<<(8*j);}
  return word;
 };
 uint32_t x=0;size_t at=0;for(;at+4<=N;at+=4)if(!read(exe+rva+uint32_t(at),x)||x!=expected(uint32_t(at)))return false;
 if(at<N){at=N-4;if(!read(exe+rva+uint32_t(at),x)||x!=expected(uint32_t(at)))return false;}return true;
}

template<class Read> bool nativeCode(uint32_t exe,const Hooks& hooks,Read& read) noexcept {
 using namespace compass_candidate_native;
 uint32_t x=0;
 if(!exe||exe>UINT32_MAX-0x54a0bc||!hooks.installed)return false;
 if(!read(exe+0x47fe78,x)||x!=0x3f800000||!read(exe+0x53c850,x)||x!=0||
    !read(exe+0x54a0bc,x)||x!=0xc0400000||!read(exe+0x49c3a8,x)||x!=0x40400000)return false;
 return candidate_effect::code(exe,true,read)&&compass_candidate::code(exe,hooks.crtFloor,read)&&
  patchedCode(exe,SplitRva,SplitBytes,SplitRelocs,SplitCount,0x14,6,hooks.splitEntry,0x2a,6,hooks.splitExit,read)&&
  patchedCode(exe,TransformRva,TransformBytes,TransformRelocs,TransformCount,0x46,5,hooks.transformEntry,0xc4,6,hooks.transformExit,read)&&
  widepicture::matchesWideNativeRange(exe,ContextScalarRva,ContextScalarBytes,ContextScalarRelocs,ContextScalarCount,read)&&
  widepicture::matchesWideNativeRange(exe,ScalarCompareRva,ScalarCompareBytes,ScalarCompareRelocs,ScalarCompareCount,read)&&
  widepicture::matchesWideNativeRange(exe,PictureRva,PictureBytes,PictureRelocs,PictureCount,read);
}

template<class Read> Result inspect(uint32_t root,uint32_t exe,uint32_t frame,const float initial[5],const Hooks& hooks,float viewportWidth,float viewportHeight,float outwardShift,Read& read) noexcept {
 Result out;auto fail=[&](Failure f,uint32_t n=0){out.failure=f;out.node=n;return out;};
 if(!root||!exe||!frame||frame>UINT32_MAX-0x1b||!initial||!std::isfinite(viewportWidth)||!std::isfinite(viewportHeight)||
    !std::isfinite(outwardShift)||viewportWidth<=0||viewportHeight<=0||outwardShift==0)return fail(Failure::Input);
 const double half=Bf2oeHudLayout::CenteredHalfWidth(viewportWidth,viewportHeight),shift=outwardShift;
 if(!std::isfinite(half)||half<=400||std::fabs(std::fabs(shift)-(half-400))>.05)return fail(Failure::Input);
 const int side=shift<0?-1:1;
 uint32_t parentPtr=0,bits=0;float parent[5];
 if(!hudnative::readParentAddress(frame,read,parentPtr)||!hudnative::readParentRect(parentPtr,read,parent)||
    std::memcmp(parent,initial,sizeof parent))return fail(Failure::Input);
 if(!hudtextedge::inspectContext(frame,read,exe).clear)return fail(Failure::Context);
 if(!nativeCode(exe,hooks,read))return fail(Failure::Code);
 enum {Limit=128,Small=32};Work pending[Limit];Node visited[Limit];Picture pictures[Small];Bar bars[Small];
 candidate_effect::Wrapper effects[Small];candidate_effect::Show shows[Small];compass_candidate::Stamp compasses[Small];float compassParents[Small][5];
 unsigned n=1,count=0,np=0,nb=0,ne=0,ns=0,nc=0,nw=0;float firstWitness[4]{};pending[0].node=root;pending[0].depth=0;std::memcpy(pending[0].parent,initial,20);
 while(n){Work cur=pending[--n];if(!cur.node||cur.node>UINT32_MAX-0xc3||cur.depth>32||count==Limit)return fail(Failure::Limit,cur.node);
  for(unsigned i=0;i<count;++i)if(visited[i].node==cur.node)return fail(Failure::Topology,cur.node);
  uint32_t v=0,draw=0,sibling=0,child=0,cb=0;if(!read(cur.node,v)||!v||v>UINT32_MAX-0x6b||!read(v+0x54,draw)||!read(cur.node+4,sibling))return fail(Failure::Topology,cur.node);
  Node s{};s.node=cur.node;s.vptr=v;s.draw=draw;s.sibling=sibling;float childParent[5];std::memcpy(childParent,cur.parent,20);
  if(draw==exe+0x4358f0||draw==exe+0x42d340){
   if(!read(v+0x68,cb)||cb!=exe+0xd2ab0||!read(cur.node+8,child))return fail(Failure::Transform,cur.node);s.callback=cb;s.child=child;
   if(draw==exe+0x42d340){hudnative::Rect local;
    if(!hudnative::readTransformRect(cur.node,read,local,s.words))return fail(Failure::Transform,cur.node);
    for(unsigned j=4;j<6;++j){float value;
     if(!read(cur.node+hudnative::TransformRectOffset+4*j,s.words[j]))return fail(Failure::Transform,cur.node);
     std::memcpy(&value,s.words+j,4);if(!std::isfinite(value))return fail(Failure::Transform,cur.node);}
    hudnative::composeTransform(childParent,local);
    if(!std::isfinite(childParent[0])||!std::isfinite(childParent[1])||local.w<0||local.h<0)return fail(Failure::Transform,cur.node);}
  }else if(draw==exe+0x435df0){
   if(ns==Small||!candidate_effect::show(cur.node,exe,read,shows[ns]))return fail(Failure::Show,cur.node);
   float a=0;std::memcpy(&a,&shows[ns].alpha,4);++ns;child=a>0?sibling:0;sibling=0;
  }else if(draw==exe+0x42c240||draw==exe+0x42c4e0){
   if(ne==Small||!candidate_effect::wrapper(cur.node,exe,read,effects[ne]))return fail(Failure::Effect,cur.node);++ne;
  }else if(draw==exe+0x42bc60){
   if(!read(v+0x68,cb))return fail(Failure::Topology,cur.node);s.callback=cb;
   if((v==exe+0x535128&&cb==exe+0x3acab0)||(v==exe+0x538f70&&cb==exe+0x3d1450)){
    if(np==Small)return fail(Failure::Limit,cur.node);Picture p{};p.node=cur.node;const uint32_t offsets[5]={8,0xc,0x1c,0x24,0x3c};
    for(unsigned j=0;j<5;++j)if(!read(cur.node+offsets[j],p.values[j]))return fail(Failure::Picture,cur.node);
    if((p.values[1]&255)||p.values[2]!=cur.node+0x20||p.values[3]!=0||(p.values[4]&255))return fail(Failure::Picture,cur.node);
    pictures[np++]=p;
    // Two distinct drawable-bound Pictures must each have a complete authored
    // rectangle inside the viewport and strictly beyond the old canvas edge;
    // the proposed outward shift would put the entire rectangle outside.
    // Texture opacity and final submitted pixels remain explicitly unknown.
    if(v==exe+0x535128&&p.values[0]&&cur.parent[2]>0&&cur.parent[3]>0){
     const double left=cur.parent[0],right=left+cur.parent[2],top=cur.parent[1],bottom=top+cur.parent[3];
     constexpr double margin=.25;
     if(left>=-half+margin&&right<=half-margin&&top>=-300+margin&&bottom<=300-margin&&
        (side<0?(right<=-400-margin&&right+shift<=-half-margin):(left>=400+margin&&left+shift>=half+margin))){
      if(!nw){std::memcpy(firstWitness,cur.parent,sizeof firstWitness);nw=1;}
      else if(firstWitness[0]!=cur.parent[0]||firstWitness[1]!=cur.parent[1]||
              firstWitness[2]!=cur.parent[2]||firstWitness[3]!=cur.parent[3])++nw;
     }
    }
    if(v==exe+0x538f70){if(nb==Small)return fail(Failure::Limit,cur.node);Bar b{};b.node=cur.node;
     if(!hudnative::readBarGeometry(cur.node,cur.parent,read,b.geometry).valid)return fail(Failure::Bar,cur.node);
     bars[nb++]=b;}
   }else if(v==exe+0x538b10&&cb==exe+0x3d0230){if(nc==Small||!compass_candidate::capture(cur.node,exe,cur.parent,read,compasses[nc]))return fail(Failure::Compass,cur.node);
    std::memcpy(compassParents[nc],cur.parent,20);++nc;
   }else return fail(Failure::Topology,cur.node);
  }else return fail(Failure::Topology,cur.node);
  visited[count++]=s;
  if(cur.node!=root&&sibling){if(n==Limit)return fail(Failure::Limit,cur.node);pending[n].node=sibling;pending[n].depth=cur.depth;std::memcpy(pending[n++].parent,cur.parent,20);}
  if(child){if(n==Limit)return fail(Failure::Limit,cur.node);pending[n].node=child;pending[n].depth=cur.depth+1;std::memcpy(pending[n++].parent,childParent,20);}
 }
 for(unsigned i=0;i<count;++i){const Node& s=visited[i];uint32_t x=0;
  if(!read(s.node,x)||x!=s.vptr||!read(s.vptr+0x54,x)||x!=s.draw||!read(s.node+4,x)||x!=s.sibling)return fail(Failure::Changed,s.node);
  if(s.callback&&(!read(s.vptr+0x68,x)||x!=s.callback))return fail(Failure::Changed,s.node);
  if((s.draw==exe+0x4358f0||s.draw==exe+0x42d340)&&(!read(s.node+8,x)||x!=s.child))return fail(Failure::Changed,s.node);
  if(s.draw==exe+0x42d340)for(unsigned j=0;j<6;++j)if(!read(s.node+hudnative::TransformRectOffset+4*j,x)||x!=s.words[j])return fail(Failure::Changed,s.node);
 }
 for(unsigned i=0;i<np;++i){const uint32_t offsets[5]={8,0xc,0x1c,0x24,0x3c};for(unsigned j=0;j<5;++j)if(!read(pictures[i].node+offsets[j],bits)||bits!=pictures[i].values[j])return fail(Failure::Changed,pictures[i].node);}
 for(unsigned i=0;i<nb;++i)if(!hudnative::sameBarGeometry(bars[i].node,bars[i].geometry,read))return fail(Failure::Changed,bars[i].node);
 for(unsigned i=0;i<ne;++i)if(!candidate_effect::sameWrapper(effects[i],exe,read))return fail(Failure::Changed,effects[i].node);
 for(unsigned i=0;i<ns;++i)if(!candidate_effect::sameShow(shows[i],exe,read))return fail(Failure::Changed,shows[i].node);
 for(unsigned i=0;i<nc;++i)if(!compass_candidate::recheck(compasses[i],exe,compassParents[i],read))return fail(Failure::Changed,compasses[i].node);
 if(!hudnative::readParentAddress(frame,read,bits)||bits!=parentPtr)return fail(Failure::Changed,frame);
 if(!hudnative::readParentRect(parentPtr,read,parent)||std::memcmp(parent,initial,sizeof parent))
  return fail(Failure::Changed,parentPtr);
 if(!hudtextedge::inspectContext(frame,read,exe).clear)return fail(Failure::Context,frame);
 if(!nativeCode(exe,hooks,read))return fail(Failure::Code);
 if(nw<2)return fail(Failure::Picture);
 out.valid=true;out.failure=Failure::None;out.visited=count;out.wrappers=ne;out.shows=ns;out.bars=nb;out.compasses=nc;out.pictureGeometryWitnesses=nw;return out;
}
}
