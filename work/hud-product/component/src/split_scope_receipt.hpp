#pragma once
#include <cstdint>
namespace hudlayout {
struct SplitFrame {uint32_t node=0,frame=0,child=0,sibling=0,parent[5]{},name[12]{};uint64_t serial=0;bool readable=false;};
struct SplitStack {
 SplitFrame frames[32]{};uint32_t depth=0,overflow=0;bool fault=false;
 template<class Read> void enter(uint32_t node,uint32_t frame,uint32_t exe,uint64_t serial,Read& read,bool capture=true)noexcept {
  if(fault)return; if(depth==32){overflow=1;fault=true;depth=0;return;}
  auto& a=frames[depth++];a=SplitFrame{};a.node=node;a.frame=frame;a.serial=serial;
  if(!capture)return;
  uint32_t v=0,p=0,name=0,draw=0;
  // Shared native Split Draw proves child/sibling and parent argument only.
  // A base Split has no proven name at +0xC: never read that extension.
  a.readable=node&&node<=UINT32_MAX-11&&frame&&frame<=UINT32_MAX-0x10&&read(node,v)&&
   (v==exe+0x5377d0||(v&&v<=UINT32_MAX-0x54&&read(v+0x54,draw)&&draw==exe+0x4358f0))&&
   read(node+8,a.child)&&a.child&&read(node+4,a.sibling)&&read(frame+0x10,p)&&p&&p<=UINT32_MAX-19;
  if(a.readable&&v==exe+0x5377d0&&node<=UINT32_MAX-15)read(node+0xc,name);
  for(unsigned i=0;i<5&&a.readable;++i)a.readable=read(p+4*i,a.parent[i]);
  // Name is evidence only, never a selector. Store raw words to avoid log injection.
  if(name&&name<=UINT32_MAX-47)for(unsigned i=0;i<12;++i){uint32_t word=0;if(!read(name+4*i,word))break;a.name[i]=word;
   if(!(word&255)||!(word&0xff00)||!(word&0xff0000)||!(word&0xff000000))break;}
 }
 template<class Read> void hydrate(uint32_t exe,Read& read)noexcept {
  for(unsigned i=0;i<depth;++i)if(!frames[i].readable){SplitStack temporary;const auto& a=frames[i];
   temporary.enter(a.node,a.frame,exe,a.serial,read);frames[i]=temporary.frames[0];}
 }
 void leave(uint32_t node,uint32_t frame)noexcept {
  // The native no-child branch reaches the same exit seam without entering.
  if(fault)return;
  if(depth&&frames[depth-1].node==node&&frames[depth-1].frame==frame){--depth;return;}
  for(unsigned i=0;i<depth;++i)if(frames[i].node==node&&frames[i].frame==frame){fault=true;depth=0;return;}
 }
};
}
