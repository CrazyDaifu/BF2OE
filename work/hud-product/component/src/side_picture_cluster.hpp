#pragma once
#include <cmath>
#include <cstdint>
#include "math/group_edge_anchor.hpp"
#include "native_hud_rect.hpp"

// Value-only, conservative candidate policy. The caller must freshly inspect
// the relevant complete native sibling segment, including temporarily hidden
// Show branches, and must prove Picture/Transform types and branch scope. It
// never claims to have inspected subtrees behind unrelated native barriers.
// No node name, MOD identifier, resource name, or digest is consulted.
// Geometry can never prove whether a MOD author intended a side anchor.
namespace hudsidecluster {
using hudnative::Rect;
struct Picture {
 uint32_t node=0,branch=0,showScope=0;Rect bounds{};
 bool nativePicture=false,ordinaryTransform=false,showControlled=false,passive=false;
};
// predicate is an identity observed from the live Show node. Distinct
// predicate objects are not proof of distinct backing variables or intent.
struct ShowScope {uint32_t node=0,parent=0,predicate=0;};
struct Evidence {
 const Picture* pictures=nullptr;unsigned count=0;uint32_t target=0,domain=0;
 const ShowScope* shows=nullptr;unsigned showCount=0;
 float width=0,height=0;
 bool siblingChainComplete=false,sameLiveDomain=false,passiveScene=false,hasOwner=false,blocked=false,wideViewport=false;
};
inline bool finite(const Rect& r)noexcept {
 return std::isfinite(r.x)&&std::isfinite(r.y)&&std::isfinite(r.w)&&std::isfinite(r.h)&&
  r.w>0&&r.h>0&&std::isfinite(r.x+r.w)&&std::isfinite(r.y+r.h);
}
inline bool possiblePicture(const Picture& p,int side)noexcept {
 const Rect& r=p.bounds;
 if(!p.node||!p.branch||!p.showScope||!p.nativePicture||!p.ordinaryTransform||!p.showControlled||!p.passive||!finite(r))return false;
 // Small in-canvas shapes, far from the centre, with bounded vertical extent.
 // These constraints intentionally do not grant any authority to an individual
 // icon; they merely select entries for the corroborating spatial cluster.
 if(r.w>60||r.h>60||r.y< -300||r.y+r.h>300||r.x< -400||r.x+r.w>400)return false;
 // Relative-centre Picture rotation can leave its authored rectangle. The
 // circumscribed circle must remain away from centre and canvas boundary for
 // every angle; this is a veto only, not a claim about exact pixels.
 const double cx=double(r.x)+double(r.w)*.5,cy=double(r.y)+double(r.h)*.5;
 const double dx=double(r.w)*.5,dy=double(r.h)*.5,radius2=dx*dx+dy*dy;
 const double inner=side<0?-100-cx:cx-100,outer=400-std::fabs(cx),vertical=300-std::fabs(cy);
 return inner>=0&&outer>=0&&vertical>=0&&inner*inner>=radius2&&outer*outer>=radius2&&vertical*vertical>=radius2;
}
inline int sideOf(const Rect& r)noexcept {return r.x+r.w<=-100?-1:r.x>=100?1:0;}
// -1 means incomplete/cyclic scope proof. A shared outer gate is fine, but
// the candidate's own Show may not contain another member's Show.
inline int scopeContains(const Evidence& e,uint32_t ancestor,uint32_t node)noexcept {
 for(unsigned depth=0;node&&depth<=e.showCount;++depth){
  unsigned i=0;while(i<e.showCount&&e.shows[i].node!=node)++i;
  if(i==e.showCount)return -1;if(node==ancestor)return 1;node=e.shows[i].parent;
 }
 return node?-1:0;
}
inline uint32_t scopePredicate(const Evidence& e,uint32_t node)noexcept {
 for(unsigned i=0;i<e.showCount;++i)if(e.shows[i].node==node)return e.shows[i].predicate;
 return 0;
}
inline int candidate(const Evidence& e)noexcept {
 enum {MaxPictures=64,MaxShows=128};
 if(!e.siblingChainComplete||!e.sameLiveDomain||!e.passiveScene||e.hasOwner||e.blocked||!e.wideViewport||
    !e.domain||!e.target||!e.pictures||!e.count||e.count>MaxPictures||!e.shows||!e.showCount||e.showCount>MaxShows)return 0;
 Bf2oeHudLayout::Canvas canvas;
 if(!Bf2oeHudLayout::ViewportCanvas(e.width,e.height,0,0,canvas)||Bf2oeHudLayout::EdgeNdcOffset(canvas)<=0)return 0;
 for(unsigned i=0;i<e.showCount;++i){if(!e.shows[i].node)return 0;
  for(unsigned j=0;j<i;++j)if(e.shows[j].node==e.shows[i].node)return 0;}
 unsigned target=e.count;
 for(unsigned i=0;i<e.count;++i){
  if(!finite(e.pictures[i].bounds))return 0;
  for(unsigned j=0;j<i;++j)if(e.pictures[j].node==e.pictures[i].node)return 0;
  if(e.pictures[i].node==e.target)target=i;
 }
 if(target==e.count||!finite(e.pictures[target].bounds))return 0;
 const int side=sideOf(e.pictures[target].bounds);if(!side)return 0;
 // Find the entire connected component, independent of the target.
 bool member[MaxPictures]{};member[target]=true;bool changed=true;
 auto adjacent=[](const Rect& a,const Rect& b)noexcept {
  const double ax=double(a.x)+double(a.w)*.5,ay=double(a.y)+double(a.h)*.5;
  const double bx=double(b.x)+double(b.w)*.5,by=double(b.y)+double(b.h)*.5;
  return std::fabs(ax-bx)<=120.0&&std::fabs(ay-by)<=std::fmax(double(a.h),double(b.h))*.6;
 };
 while(changed){changed=false;
  for(unsigned i=0;i<e.count;++i)if(!member[i]){
   for(unsigned j=0;j<e.count;++j)if(member[j]&&adjacent(e.pictures[i].bounds,e.pictures[j].bounds)){
    member[i]=true;changed=true;break;
   }
  }
 }
 double centers[MaxPictures]{};unsigned indices[MaxPictures]{},count=0;
 for(unsigned i=0;i<e.count;++i)if(member[i]){
  const auto& p=e.pictures[i];
  if(sideOf(p.bounds)!=side||!possiblePicture(p,side)||scopeContains(e,p.showScope,p.showScope)!=1||!scopePredicate(e,p.showScope))return 0;
  // A newly admitted inset may only join members whose existing geometry
  // policy either picks the same edge or leaves room for this cluster hint.
  hudanchor::Group g;g.add(p.bounds.x,p.bounds.y);g.add(p.bounds.x+p.bounds.w,p.bounds.y);
  g.add(p.bounds.x,p.bounds.y+p.bounds.h);g.add(p.bounds.x+p.bounds.w,p.bounds.y+p.bounds.h);g.finish(true,true);
  const auto existing=hudanchor::choose(g,e.width,e.height);
  if(existing.reason!=hudanchor::Reason::NotNearEdge&&
     !(existing.reason==hudanchor::Reason::Edge&&existing.side==side))return 0;
  indices[count]=i;centers[count]=double(p.bounds.x)+double(p.bounds.w)*.5;++count;
 }
 // Sort positions and fail closed on chained, non-transitive near-duplicates.
 for(unsigned i=1;i<count;++i){const double x=centers[i];const unsigned index=indices[i];unsigned j=i;
  while(j&&centers[j-1]>x){centers[j]=centers[j-1];indices[j]=indices[j-1];--j;}centers[j]=x;indices[j]=index;
 }
 unsigned positions=0,start=0;
 while(start<count){unsigned end=start+1;while(end<count&&centers[end]-centers[end-1]<8.0)++end;
  if(centers[end-1]-centers[start]>=8.0)return 0;
  ++positions;start=end;
 }
 for(unsigned i=0;i<count;++i)for(unsigned j=0;j<i;++j){
  const auto& a=e.pictures[indices[i]];const auto& b=e.pictures[indices[j]];
  const bool samePosition=std::fabs(centers[i]-centers[j])<8.0;
  const int ab=scopeContains(e,a.showScope,b.showScope),ba=scopeContains(e,b.showScope,a.showScope);
  if(ab<0||ba<0)return 0;
  if(!samePosition&&(a.branch==b.branch||a.showScope==b.showScope||
     scopePredicate(e,a.showScope)==scopePredicate(e,b.showScope)||ab||ba))return 0;
 }
 if(positions<3||centers[count-1]-centers[0]<32.0||centers[count-1]-centers[0]>160.0)return 0;
 return side;
}
}
