#pragma once
#include "hud_outer_sibling.hpp"
#include "math/group_edge_anchor.hpp"
#include "native_bar_geometry.hpp"
#include "native_hud_rect.hpp"
#include "partial_alpha_contract.hpp"
#include "predicate_proof.hpp"

namespace hudvehicle {
struct ArmorPanelMember {
 uint32_t node=0;
 hudnative::Rect bounds{};
};
struct ArmorPanel {
 int side=0;
 unsigned count=0;
 ArmorPanelMember members[8]{};
 int sideFor(uint32_t node)const noexcept {
  for(unsigned i=0;i<count;++i)if(members[i].node==node)return side;
  return 0;
 }
};

namespace armor_detail {
enum class Role { None, Picture, Bar, Text };
struct Candidate {
 ArmorPanelMember member{};
 Role role=Role::None;
};

// Only the small coordinate-related read set from this inspection is retained.
// A reader failure, size limit or changing word invalidates the whole proof.
template<class Read> struct Snapshot {
 enum { Capacity=1024 };
 struct Word {uint32_t address,value;};
 Read& read;
 Word words[Capacity];
 unsigned count=0;
 bool bad=false;
 bool operator()(uint32_t address,uint32_t& value)noexcept {
  if(bad||count==Capacity||!read(address,value)){bad=true;return false;}
  words[count++]={address,value};
  return true;
 }
 bool unchanged()noexcept {
  if(bad)return false;
  for(unsigned i=0;i<count;++i){
   uint32_t now=0;
   if(!read(words[i].address,now)||now!=words[i].value)return false;
  }
  return true;
 }
};

inline int bottomSide(const hudnative::Rect& rect)noexcept {
 const double right=double(rect.x)+rect.w,bottom=double(rect.y)+rect.h;
 if(rect.w<=0||rect.w>240||rect.h<=0||rect.h>120||
    rect.y<150||bottom>340||rect.x< -400||right>400)return 0;
 if(right<=-100)return -1;
 if(rect.x>=100)return 1;
 return 0;
}
inline bool contains(const hudnative::Rect& outer,const hudnative::Rect& inner,bool strict)noexcept {
 const double left=outer.x,top=outer.y,right=left+outer.w,bottom=top+outer.h;
 const double innerRight=double(inner.x)+inner.w,innerBottom=double(inner.y)+inner.h;
 return strict?inner.x>left&&inner.y>top&&innerRight<right&&innerBottom<bottom:
  inner.x>=left&&inner.y>=top&&innerRight<=right&&innerBottom<=bottom;
}

template<class Read> Role inspectMember(uint32_t node,uint32_t exe,uint32_t armorBinding,const hudnative::Rect& bounds,
 Snapshot<Read>& read,bool& partialShow)noexcept {
 // Builder leaves are one native draw followed by no sibling, possibly behind
 // a Show, a non-drawing Split, or a typed alpha/color wrapper.
 for(unsigned depth=0;node&&depth<10;++depth){
  hudanchor::HudOuterSibling h;
  if(node>UINT32_MAX-0x8fu||!hudanchor::readHudOuterSibling(node,read,h))return Role::None;
  if(h.draw==exe+0x435df0u){
   if(h.vptr!=exe+0x5386c8u)return Role::None;
   float alpha=0.f;
   if(hudanchor::readHudShowAlpha(node,read,h.showAlpha,alpha)!=hudanchor::HudShowAlpha::Visible)return Role::None;
   if(alpha<1.f){
    uint32_t predicate=0;
    if(!read(node+8,predicate)||(predicate&&!fadepredicate::inspect(predicate,exe,read.read).safe))return Role::None;
    partialShow=true;
   }
   node=h.next;
   continue;
  }
  uint32_t callback=0;
  if(!read(h.vptr+0x68u,callback))return Role::None;
  if(h.draw==exe+0x42c240u||h.draw==exe+0x42c4e0u){
   uint32_t effect=0;
   if(callback!=exe+0xd2ab0u||!read(node+8,effect))return Role::None;
   if(effect){
    partialalpha::Effect stamp;
    if(!partialalpha::capture(effect,exe,read,stamp))return Role::None;
   }
   node=h.next;
   continue;
  }
  if(h.next)return Role::None;
  if(h.draw==exe+0x4358f0u){
   if(callback!=exe+0xd2ab0u||!read(node+8,node))return Role::None;
   continue;
  }
  if(h.draw!=exe+0x42bc60u)return Role::None;
  if((h.vptr==exe+0x5360c0u||h.vptr==exe+0x539a70u)&&callback==exe+0x3d39b0u)return Role::Text;
  const bool picture=h.vptr==exe+0x535128u&&callback==exe+0x3acab0u;
  const bool bar=h.vptr==exe+0x538f70u&&callback==exe+0x3d1450u;
  if(!picture&&!bar)return Role::None;
  uint32_t center=0,angleBinding=0,angle=0,extra=0;
  if(!read(node+0xcu,center)||(center&255)||!read(node+0x1cu,angleBinding)||angleBinding!=node+0x20u||
     !read(node+0x24u,angle)||(angle&0x7fffffffu)||!read(node+0x3cu,extra)||(extra&255))return Role::None;
  if(picture)return Role::Picture;
  uint32_t binding=0;
  if(!read(node+0x88u,binding)||binding!=armorBinding)return Role::None;
  // The geometry helper verifies the native border/orientation contract and
  // checks the dynamic value for finiteness. The value itself can change.
  auto readBarWord=[&](uint32_t address,uint32_t& value)noexcept {
   return address==armorBinding?read.read(address,value):read(address,value);
  };
  hudnative::BarGeometry geometry;
  const float rect[4]={bounds.x,bounds.y,bounds.w,bounds.h};
  return hudnative::readBarGeometry(node,rect,readBarWord,geometry).valid?Role::Bar:Role::None;
 }
 return Role::None;
}
} // namespace armor_detail

// The current Split may contain unrelated rows and icons. Only members in
// the one compact frame around its exact VehicleArmor Bar share an edge.
template<class Read> ArmorPanel inspectArmorPanel(uint32_t root,uint32_t exe,const float* parent,uint32_t armorBinding,
                                                Read& source)noexcept {
 using namespace armor_detail;
 enum { MaxSiblings=64,MaxCandidates=32 };
 if(!root||root>UINT32_MAX-0x1bu||!exe||exe>UINT32_MAX-0x54b200u||!armorBinding||
    armorBinding>UINT32_MAX-3||!parent||!hudnative::finiteRect(parent))return {};
 const hudnative::Rect basis{parent[0],parent[1],parent[2],parent[3]};
 Snapshot<Read> read{source};
 hudanchor::HudOuterSibling split;
 uint32_t callback=0,node=0;
 if(!hudanchor::readHudOuterSibling(root,read,split)||split.draw!=exe+0x4358f0u||
    !read(split.vptr+0x68u,callback)||callback!=exe+0xd2ab0u||!read(root+8,node))return {};
 Candidate candidates[MaxCandidates];
 unsigned count=0,visited=0,bar=MaxCandidates;
 bool partialShow=false;
 for(;node;){
  if(node==root||node>UINT32_MAX-0x1bu||visited++==MaxSiblings)return {};
  hudanchor::HudOuterSibling h;
  if(!hudanchor::readHudOuterSibling(node,read,h))return {};
  if(h.draw==exe+0x435df0u){
   if(h.vptr!=exe+0x5386c8u)return {};
   float alpha=0.f;
   const auto visibility=hudanchor::readHudShowAlpha(node,read,h.showAlpha,alpha);
   if(visibility==hudanchor::HudShowAlpha::Hidden)break;
   if(visibility!=hudanchor::HudShowAlpha::Visible)return {};
   if(alpha<1.f){
    uint32_t predicate=0;
    if(!read(node+8,predicate)||(predicate&&!fadepredicate::inspect(predicate,exe,source).safe))return {};
    partialShow=true;
   }
  }else if(h.draw==exe+0x42d340u){
   hudnative::Rect local;
   if(!hudnative::readTransformRect(node,read,local))return {};
   const auto rect=hudnative::composeTransform(basis,local);
   if(bottomSide(rect)){
    if(!read(h.vptr+0x68u,callback))return {};
    if(callback==exe+0xd2ab0u){
     uint32_t child=0;
     if(!read(node+8,child))return {};
     bool memberFade=false;
     const Role role=inspectMember(child,exe,armorBinding,rect,read,memberFade);
     if(role!=Role::None){
      if(count==MaxCandidates||(role==Role::Bar&&bar!=MaxCandidates))return {};
      if(role==Role::Bar)bar=count;
      candidates[count++]={{node,rect},role};
      partialShow=partialShow||memberFade;
     }
    }
   }
  }else if(h.draw==exe+0x42c240u||h.draw==exe+0x42c4e0u){
   uint32_t effect=0;
   if(!read(h.vptr+0x68u,callback)||callback!=exe+0xd2ab0u||!read(node+8,effect))return {};
   if(effect){
    partialalpha::Effect stamp;
    if(!partialalpha::capture(effect,exe,read,stamp))return {};
   }
  }else if(h.draw==exe+0x4358f0u||h.draw==exe+0x42bc60u){
   if(!read(h.vptr+0x68u,callback)||callback!=exe+0xd2ab0u)return {};
  }else return {};
  node=h.next;
 }
 if(bar==MaxCandidates)return {};
 const auto& fill=candidates[bar].member.bounds;
 const int side=bottomSide(fill);
 const hudnative::Rect* frame=nullptr;
 ArmorPanel out;
 out.side=side;
 out.members[out.count++]=candidates[bar].member;
 for(unsigned i=0;i<count;++i){
  const auto& picture=candidates[i].member.bounds;
  if(candidates[i].role!=Role::Picture||bottomSide(picture)!=side||!contains(picture,fill,true))continue;
  hudanchor::Group group;
  group.add(picture.x,picture.y);group.add(picture.x+picture.w,picture.y+picture.h);
  group.add(picture.x,picture.y+picture.h);group.finish(true,true);
  if(hudanchor::classifyEdge(group).side!=side)return {};
  if(frame&&(std::fabs(frame->x-picture.x)>4||std::fabs(frame->y-picture.y)>4||
             std::fabs(frame->w-picture.w)>4||std::fabs(frame->h-picture.h)>4))return {};
  if(out.count==sizeof out.members/sizeof out.members[0])return {};
  if(!frame)frame=&picture;
  out.members[out.count++]=candidates[i].member;
 }
 if(!frame)return {};
 for(unsigned i=0;i<count;++i){
  const auto& text=candidates[i].member.bounds;
  if(candidates[i].role!=Role::Text||bottomSide(text)!=side||!contains(*frame,text,false))continue;
  if(out.count==sizeof out.members/sizeof out.members[0])return {};
  out.members[out.count++]=candidates[i].member;
 }
 // Stable typed color/alpha wrappers need only their live method identities.
 // The expensive complete code check is only for a native Show in transition,
 // because that branch can invoke a predicate and synthesize a draw context.
 if(partialShow&&!partialalpha::verifyPartialCode(exe,true,source))return {};
 if(!read.unchanged())return {};
 return out;
}
} // namespace hudvehicle
