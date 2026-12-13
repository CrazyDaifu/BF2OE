#pragma once
#include "hud_outer_sibling.hpp"
#include "map_companion_role.hpp"
#include "tree_layout_bounds.hpp"
namespace hudanchor {
struct MiniMapLayout {uint32_t mask=0,node=0;int side=0;float rect[4]{};};
template<class Read> MiniMapLayout readMiniMapLayoutFromHeader(uint32_t node,uint32_t exe,uint32_t v,Read& read)noexcept {
 MiniMapLayout out;uint32_t draw=0,callback=0;
 if(!node||node>UINT32_MAX-0x7a0||v!=exe+0x530188)return out;
 out.node=node;
 if(!read(v+0x54,draw)||draw!=exe+0x42d340||!read(v+0x68,callback)||callback!=exe+0x384a80)return out;
 out.mask=4;uint32_t flags=0,x=0,y=0,rx=0,ry=0,w=0,h=0,rw=0,rh=0;
 if(read(node+0x690,flags)&&!(flags&0xffffff)&&
    read(node+0x780,x)&&read(node+0x784,y)&&read(node+0x788,rx)&&read(node+0x78c,ry)&&
    read(node+0x778,w)&&read(node+0x77c,h)&&read(node+0x798,rw)&&read(node+0x79c,rh)&&x==rx&&y==ry&&w==rw&&h==rh){
  out.mask=12;std::memcpy(out.rect,&x,4);std::memcpy(out.rect+1,&y,4);std::memcpy(out.rect+2,&w,4);std::memcpy(out.rect+3,&h,4);
  out.side=miniMapSide(out.rect[0],out.rect[1],out.rect[2],out.rect[3]);
 }
 return out;
}
template<class Read> MiniMapLayout readMiniMapLayout(uint32_t node,uint32_t exe,Read& read)noexcept {
 uint32_t v=0;if(!node||node>UINT32_MAX-0x7a0||!read(node,v))return {};
 return readMiniMapLayoutFromHeader(node,exe,v,read);
}
inline bool sameMiniMap(const MiniMapLayout& a,const MiniMapLayout& b)noexcept {
 return a.node&&a.node==b.node&&a.mask==12&&b.mask==12&&!std::memcmp(a.rect,b.rect,16);
}
template<class Read> bool readHudMapOwner(uint32_t exe,Read& read,uint32_t& manager,uint32_t& map)noexcept {
 uint32_t type=0;manager=map=0;
 return exe&&exe<=UINT32_MAX-0x610893u&&read(exe+0x610890u,manager)&&manager&&manager<=UINT32_MAX-0xfbu&&
  read(manager,type)&&type==exe+0x526130u&&read(manager+0xf8u,map);
}
template<class Read> bool sameActiveMiniMap(uint32_t exe,uint32_t manager,const MiniMapLayout& expected,Read& read)noexcept {
 uint32_t current=0,map=0;
 return readHudMapOwner(exe,read,current,map)&&current==manager&&map==expected.node&&
  sameMiniMap(expected,readMiniMapLayout(map,exe,read));
}
enum class CompanionFailure { None, Scope, Parent, Identity, Mode, Geometry, NoCompanion, Read, Cycle, Limit, Changed };
struct MapCompanionResult {int side=0;uint32_t companion=0;unsigned links=0,branches=0,nodes=0,reads=0;CompanionFailure failure=CompanionFailure::NoCompanion;};
struct MapCompanionLimits {enum { Links=256, Branches=128, Nodes=1024, Reads=16384 };};
template<class Read> struct CompanionRead {
 Read& source;unsigned reads=0;bool failed=false,limited=false;
 bool operator()(uint32_t p,uint32_t& value)noexcept {
  if(failed||limited)return false;if(reads==MapCompanionLimits::Reads){limited=true;return false;}
  ++reads;if(!source(p,value)){failed=true;return false;}return true;
 }
};
inline bool containsMapCenter(const Group& group,double x,double y)noexcept {
 const auto& b=group.bounds;
 // A touching border or a sparse unrelated nearby label is not a containing
 // companion. The caller supplies a complete, independently admitted group.
 return x>b.left&&x<b.right&&y>b.top&&y<b.bottom;
}
inline bool coversMapHeader(const Group& group,const MiniMapLayout& mini)noexcept {
 const auto& b=group.bounds;
 const double x=mini.rect[0],y=mini.rect[1],right=x+mini.rect[2],centerY=y+double(mini.rect[3])*.5;
 // A complete header spans both horizontal edges of this exact native mini.
 // Exact top alignment and a bottom strictly above its centre distinguish it
 // from an inset label, a corner touch or a merely nearby passive rectangle.
 return b.left<=x&&b.right>=right&&b.top==y&&b.bottom>y&&b.bottom<centerY;
}
inline bool miniMapFooter(const TreeLayout& layout,const MiniMapLayout& mini)noexcept {
 const auto& b=layout.group.bounds;const double x=mini.rect[0],y=mini.rect[1],w=mini.rect[2],h=mini.rect[3];
 const double span=b.right-b.left,height=b.bottom-b.top,cx=x+w*.5,center=(b.left+b.right)*.5;
 // Native Bar-only strips straddling the mini's lower edge are one companion.
 // Keep ordinary labels, pictures and broad panels at their authored origins.
 // A majority horizontal overlap and bounded centre error exclude nearby bars.
 return layout.leaves&&layout.barLeaves==layout.leaves&&span>=w*.25&&span<=w&&height>0&&height<=h*.25&&
  b.top>y+h*.5&&b.top<y+h&&b.bottom>y+h&&
  std::fmin(b.right,x+w)-std::fmax(b.left,x)>span*.5&&std::fabs(center-cx)<=w*.25;
}
struct MiniMapCompanionObservation {
 uint32_t manager=0;
 MiniMapLayout mini{};
 uint32_t roles=0;
};
// A complete passive frame/header may overhang the old horizontal canvas while its
// independently typed native mini rectangle is ordinary and wholly in-canvas.
// Borrow only that exact mini's side, never classify its art/name or peel an
// inset child out of a broad/mixed group. The caller owns current HUD scope.
// An optional observation describes this geometric candidate and the exact
// active mini that supplied its side. It does not prove shared draw ownership.
template<class Read> int nativeMiniMapCompanionSide(const TreeLayout& layout,const float* parent,uint32_t exe,Read& source,
 float* offsetX=nullptr,MiniMapCompanionObservation* observation=nullptr)noexcept {
 if(offsetX)*offsetX=0;
 if(observation)*observation={};
 if(!hudnative::isCenteredCanvas(parent)||!layout.valid||layout.fullCanvas||layout.flowLeaves||
    !exe||exe>UINT32_MAX-0x610893)return 0;
 const int side=authoredSide(layout.group);if(side!=-1&&side!=1)return 0;
 CompanionRead<Read> read{source};uint32_t manager=0,map=0;
 if(!readHudMapOwner(exe,read,manager,map))return 0;
 const auto mini=readMiniMapLayout(map,exe,read);
 if(mini.mask!=12||mini.side!=side)return 0;
 const double cx=double(mini.rect[0])+double(mini.rect[2])*.5;
 const double cy=double(mini.rect[1])+double(mini.rect[3])*.5;
 const bool footer=miniMapFooter(layout,mini);
 const bool frame=containsMapCenter(layout.group,cx,cy);
 const bool header=(!frame||observation)&&coversMapHeader(layout.group,mini);
 if(!frame&&!header&&!footer)return 0;
 // Do not retain a pointer or a previous-frame success. A mode/target or owner
 // change during this bounded inspection invalidates this one decision.
 if(!sameActiveMiniMap(exe,manager,mini,read))return 0;
 if(footer&&offsetX)*offsetX=float(cx-(layout.group.bounds.left+layout.group.bounds.right)*.5);
 if(observation){
  const uint32_t roles=(frame?uint32_t(MiniMapCompanionRole::Frame):0)|
   (header?uint32_t(MiniMapCompanionRole::Header):0)|(footer?uint32_t(MiniMapCompanionRole::Footer):0);
  *observation={manager,mini,roles};
 }
 return side;
}
// This is one call-stack-local decision. The current Map branch is excluded;
// its GridSplit and material footprint cannot authorize their own placement.
template<class Read> MapCompanionResult findMiniMapCompanion(uint32_t domain,uint32_t mapBranch,const MiniMapLayout& expected,
 const float* domainParent,const float* mapParent,uint32_t exe,float width,float height,Read& source)noexcept {
 CompanionRead<Read> read{source};MapCompanionResult result;LayoutVisitBudget visits;
 auto finish=[&](CompanionFailure why,int side=0,uint32_t companion=0){
  result.failure=read.limited?CompanionFailure::Limit:read.failed?CompanionFailure::Read:why;
  result.reads=read.reads;result.nodes=result.links+visits.count;
  if(result.failure==CompanionFailure::None){result.side=side;result.companion=companion;}return result;
 };
 if(!domainParent||!mapParent)return finish(CompanionFailure::Parent);
 // Only the original centered 800x600 parent is established for this fallback.
 // A translated/re-sized domain or intermediate carrier needs more evidence;
 // do not guess a coordinate conversion or compose a native local twice.
 if(!hudnative::isCenteredCanvas(domainParent)||std::memcmp(domainParent,mapParent,16))return finish(CompanionFailure::Parent);
 uint32_t domainVptr=0,domainDraw=0,first=0;
 if(!domain||!mapBranch||domain>UINT32_MAX-11u||!exe||exe>UINT32_MAX-0x4358f0u||
    !read(domain,domainVptr)||!domainVptr||domainVptr>UINT32_MAX-0x57u||
    !read(domainVptr+0x54,domainDraw)||domainDraw!=exe+0x4358f0u||!read(domain+8,first))
  return finish(CompanionFailure::Scope);
 const auto mini=readMiniMapLayout(expected.node,exe,read);
 if(!mini.node||mini.node!=expected.node)return finish(CompanionFailure::Identity);
 if(mini.mask!=12||expected.mask!=12)return finish(CompanionFailure::Mode);
 if(!sameMiniMap(mini,expected)||mini.side)return finish(CompanionFailure::Identity);
 const MiniMapGeometry rect{mini.rect[0],mini.rect[1],mini.rect[2],mini.rect[3]};
 const int side=rect.legacySide();
 if(!side)return finish(CompanionFailure::Geometry);
 uint32_t node=first;
 HudOuterSibling links[MapCompanionLimits::Links];uint32_t branches[MapCompanionLimits::Branches];bool matched=false;
 // Close the full structural sibling chain before accepting a payload proof.
 // Show nodes govern the downstream +4 chain; context wrappers are passive
 // only at their exact empty callback. Never treat either +8 as a child.
 while(node){
  for(unsigned i=0;i<result.links;++i)if(links[i].node==node)return finish(CompanionFailure::Cycle);
  if(result.links==MapCompanionLimits::Links||node>UINT32_MAX-0x28)return finish(CompanionFailure::Limit);
  auto& link=links[result.links];
  if(!readHudOuterSibling(node,read,link))return finish(CompanionFailure::Read);
  ++result.links;
  if(link.draw==exe+0x435df0){
   const auto alpha=readHudOuterShowAlpha(link,read);
   if(alpha==HudShowAlpha::Unreadable)return finish(CompanionFailure::Read);
   if(alpha==HudShowAlpha::Invalid)return finish(CompanionFailure::Geometry);
   if(alpha==HudShowAlpha::Hidden)break;
  }else if(link.draw==exe+0x42c240||link.draw==exe+0x42c4e0){
   uint32_t callback=0;
   if(!read(link.vptr+0x68,callback)||callback!=exe+0xd2ab0)return finish(CompanionFailure::Scope);
  }else{
   if(result.branches==MapCompanionLimits::Branches)return finish(CompanionFailure::Limit);
   branches[result.branches++]=node;if(node==mapBranch)matched=true;
  }
  node=link.next;
 }
 if(!matched)return finish(CompanionFailure::Identity);
 visits.limit=MapCompanionLimits::Nodes-result.links;
 const auto excluded=inspectLayout(mapBranch,exe,domainParent,read,&visits,true);
 if(excluded.evidence.reason!=TopologyFailure::Map||excluded.evidence.node!=mini.node)
  return finish(excluded.evidence.reason==TopologyFailure::Cycle?CompanionFailure::Cycle:
                excluded.evidence.reason==TopologyFailure::Limit?CompanionFailure::Limit:CompanionFailure::Identity);
 const auto containingGroup=[&](const TreeLayout& layout)noexcept ->const Group* {
  if(!layout.valid||layout.fullCanvas||layout.flowLeaves)return nullptr;
  const auto whole=choose(layout.group,width,height);
  // Complete authored overscan cannot lend authority through its inset children.
  if(whole.reason==Reason::ManualOrOverscan)return nullptr;
  const Group* group=whole.side==side?&layout.group:nullptr;
  if(!group&&!whole.side&&chooseSideCluster(layout,side,width,height).side==side)group=side<0?&layout.left:&layout.right;
  return group&&containsMapCenter(*group,rect.centerX(),rect.centerY())?group:nullptr;
 };
 uint32_t companion=0;Bounds companionBounds{};
 for(unsigned i=0;i<result.branches;++i){const uint32_t candidate=branches[i];if(candidate==mapBranch)continue;
  const auto layout=inspectLayout(candidate,exe,domainParent,read,&visits,true);
  if(read.failed||read.limited)return finish(CompanionFailure::Read);
  if(layout.evidence.reason==TopologyFailure::Cycle)return finish(CompanionFailure::Cycle);
  if(layout.evidence.reason==TopologyFailure::Limit)return finish(CompanionFailure::Limit);
  if(layout.evidence.reason==TopologyFailure::HeaderRead||layout.evidence.reason==TopologyFailure::LinkRead||layout.evidence.reason==TopologyFailure::PayloadRead)
   return finish(CompanionFailure::Read);
  const auto* group=containingGroup(layout);
  if(group&&!companion){companion=candidate;companionBounds=group->bounds;}
 }
 if(companion){
  // Re-read the chosen branch after the sibling scan. A fresh mini rectangle
  // alone cannot prove that the frame still belongs to its drawable subtree.
  LayoutVisitBudget recheck;recheck.limit=visits.limit-visits.count;
  const auto current=inspectLayout(companion,exe,domainParent,read,&recheck,true);
  const auto* group=containingGroup(current);
  if(!group||std::memcmp(&group->bounds,&companionBounds,sizeof companionBounds)){
   visits.count+=recheck.count;
   return finish(current.evidence.reason==TopologyFailure::Limit?CompanionFailure::Limit:CompanionFailure::Changed);
  }
  const auto currentMapBranch=inspectLayout(mapBranch,exe,domainParent,read,&recheck,true);
  visits.count+=recheck.count;
  if(currentMapBranch.evidence.reason!=TopologyFailure::Map||currentMapBranch.evidence.node!=mini.node)
   return finish(currentMapBranch.evidence.reason==TopologyFailure::Limit?CompanionFailure::Limit:CompanionFailure::Changed);
  uint32_t again=0;
  if(!read(domain,again)||again!=domainVptr||!read(domainVptr+0x54,again)||again!=domainDraw||
     !read(domain+8,again)||again!=first)return finish(CompanionFailure::Changed);
  for(unsigned i=0;i<result.links;++i){const auto& link=links[i];
   if(!sameHudOuterSibling(exe,link,read))return finish(CompanionFailure::Changed);
   if((link.draw==exe+0x42c240||link.draw==exe+0x42c4e0)&&
      (!read(link.vptr+0x68,again)||again!=exe+0xd2ab0))return finish(CompanionFailure::Changed);
  }
  if(!sameMiniMap(mini,readMiniMapLayout(mini.node,exe,read)))return finish(CompanionFailure::Identity);
  return finish(CompanionFailure::None,side,companion);
 }
 return finish(CompanionFailure::NoCompanion);
}
}
