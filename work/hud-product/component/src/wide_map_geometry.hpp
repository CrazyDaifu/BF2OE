#pragma once
#include "tree_layout_bounds.hpp"

namespace hudanchor {
inline bool wideMapInsetPicture(const TreeLayout& layout,float shift)noexcept {
 const auto& b=layout.group.bounds;
 // Keep this separate from an enclosing frame. Only a complete passive
 // Picture beside the map can be moved wholly underneath it by anchoring.
 return layout.leaves==1&&layout.pictureLeaves==1&&b.left>=-400.f&&b.right<=400.f&&
  b.top>=-300.f&&b.bottom<=300.f&&authoredSide(layout.group)==(shift<0?-1:1);
}
inline bool shiftCoversInsetPicture(const Bounds& b,const MiniMapGeometry& map,double half,float shift)noexcept {
 if(!map.valid()||!std::isfinite(half)||half<=400||!std::isfinite(shift)||shift==0.f)return false;
 const double center=map.centerX(),pictureCenter=(double(b.left)+b.right)*.5;
 // A map whose centre lies outside the legacy canvas cannot take the
 // standard mini-map placement or borrow a legacy companion's side.
 if((shift<0?center>=-400||map.right()>0||pictureCenter<=map.right():
             center<=400||map.x<0||pictureCenter>=map.x)||std::fabs(center)>half)return false;
 const double left=double(b.left)+shift,right=double(b.right)+shift;
 return left>map.x&&right<map.right()&&left>=-half&&right<=half&&b.top>map.y&&b.bottom<map.bottom();
}
// Cheap value-only prefilter. The live typed Map / same-domain proof is still
// mandatory: an outboard rectangle by itself has no placement authority.
inline bool wideMapOutwardClip(const TreeLayout& layout,float width,float height,float shift)noexcept {
 if(!layout.valid||layout.fullCanvas||layout.flowLeaves||!layout.leaves||
    !layout.group.closed||layout.group.fault||!layout.group.mappingEquivalent||layout.group.vertices<3||
    !std::isfinite(width)||!std::isfinite(height)||!std::isfinite(shift)||width<=0||height<=0||shift==0)return false;
 const auto& b=layout.group.bounds;
 if(!std::isfinite(b.left)||!std::isfinite(b.top)||!std::isfinite(b.right)||!std::isfinite(b.bottom)||
    !(b.right>b.left)||!(b.bottom>b.top))return false;
 const double half=Bf2oeHudLayout::CenteredHalfWidth(width,height),delta=shift;
 if(!std::isfinite(half)||half<=400)return false;
 if((delta<0&&!(b.left< -400.f&&b.right<0.f))||(delta>0&&!(b.right>400.f&&b.left>0.f)))return false;
 const double before=horizontalVisibleSpan(b.left,b.right,half,0);
 return before>0&&horizontalVisibleSpan(b.left,b.right,half,delta)<before;
}
}
