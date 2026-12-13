#pragma once
#include "../../../../native/widescreen_hud/layout_policy.hpp"
#include "finite_float.hpp"
#include <cmath>
#include <cstdint>
namespace hudanchor {
// Policy in uncompressed 800x600 design coordinates. Runtime admission uses
// authored leaf rectangles, not a subset of the vertices seen in earlier frames.
// Finite geometry still cannot recover an arbitrary MOD author's intent.
struct Bounds {float left=0,top=0,right=0,bottom=0;};
inline double horizontalVisibleSpan(double left,double right,double half,double shift)noexcept {
 return std::fmax(0.0,std::fmin(right+shift,half)-std::fmax(left+shift,-half));
}
// Use the native corner carrier's existing two-unit rounding tolerance.
inline bool pushesAuthoredEdgeOutOfView(double edge,double half,float shift)noexcept {
 if(!std::isfinite(half)||!std::isfinite(edge)||!hudmath::finiteFloat(shift)||shift==0)return false;
 const double outward=shift<0?-edge:edge;
 return outward>402.0&&outward<=half&&outward+std::fabs(shift)>half;
}
inline bool clipsAlreadyOutboardX(const Bounds& b,double half,float shift)noexcept {
 if(!hudmath::finiteFloat(b.left)||!hudmath::finiteFloat(b.right)||b.left>=b.right)return false;
 return shift<0?b.right<=0.f&&pushesAuthoredEdgeOutOfView(b.left,half,shift):
                b.left>=0.f&&pushesAuthoredEdgeOutOfView(b.right,half,shift);
}
enum class Reason { Edge, Incomplete, Invalid, ManualOrOverscan, BroadOrCentral, NotNearEdge, MappingUnknown };
struct Result {int side=0;float ndcOffset=0;Reason reason=Reason::Incomplete;};
struct Group {
 Bounds bounds{};uint32_t vertices=0;bool closed=false,fault=false,mappingEquivalent=false;
 void add(float x,float y) noexcept {
  if(closed||!hudmath::finiteFloat(x)||!hudmath::finiteFloat(y)||vertices==UINT32_MAX){fault=true;return;}
  if(!vertices)bounds={x,y,x,y};else{if(x<bounds.left)bounds.left=x;if(x>bounds.right)bounds.right=x;
   if(y<bounds.top)bounds.top=y;if(y>bounds.bottom)bounds.bottom=y;}++vertices;
 }
 void finish(bool entireSubtreeObserved,bool sameCenteredMapping)noexcept {
  closed=entireSubtreeObserved;mappingEquivalent=sameCenteredMapping;
 }
};
// Membership only. A complete parent's choose() result supplies edge, extent
// and canvas authority; an inset child need not independently touch that edge.
inline int authoredSide(const Group& g,float centerInset=100)noexcept {
 if(!g.closed||g.fault||!g.mappingEquivalent||g.vertices<3)return 0;
 const auto& b=g.bounds;
 if(!hudmath::finiteFloat(b.left)||!hudmath::finiteFloat(b.top)||!hudmath::finiteFloat(b.right)||!hudmath::finiteFloat(b.bottom)||
    !(b.right>b.left)||!(b.bottom>b.top))return 0;
 if(b.right<=-centerInset)return -1;
 if(b.left>=centerInset)return 1;
 return 0;
}
// A proposed move can remove almost all of a currently usable horizontal span
// even when some of the authored allocation was already outside the viewport.
inline bool moveHidesHorizontalBounds(const Bounds& b,double half,float shift)noexcept {
 if(!hudmath::finiteFloat(b.left)||!hudmath::finiteFloat(b.right)||
    !std::isfinite(half)||!hudmath::finiteFloat(shift)||half<=0||shift==0)return false;
 const double span=double(b.right)-b.left;
 return span>0&&horizontalVisibleSpan(b.left,b.right,half,0)*2>=span&&
  horizontalVisibleSpan(b.left,b.right,half,shift)*4<span;
}
inline bool cornerMoveHidesGroup(const Group& g,float width,float height,float shift)noexcept {
 return g.closed&&!g.fault&&g.mappingEquivalent&&g.vertices>=3&&hudmath::finiteFloat(width)&&
  hudmath::finiteFloat(height)&&width>0&&height>0&&
  moveHidesHorizontalBounds(g.bounds,Bf2oeHudLayout::CenteredHalfWidth(width,height),shift);
}
// A Transform with its own outboard edge can place an inset group next to a
// neighboring widget. Preserve its authored origin even when the currently
// visible leaves are all inset. For a canvas-sized carrier, require actual
// near-loss of visible content as well: its rectangle can span unrelated UI.
inline bool clipsAuthoredTransform(const Bounds& root,const Group& group,float width,float height,float shift)noexcept {
 if(!(root.left<root.right)||authoredSide(group,0)!=(shift<0?-1:1))return false;
 const double half=Bf2oeHudLayout::CenteredHalfWidth(width,height);
 const auto& b=group.bounds;
 const bool left=shift<0;
 if(!pushesAuthoredEdgeOutOfView(left?root.left:root.right,half,shift))return false;
 const bool oneSide=left?root.right<=0.f:root.left>=0.f;
 return (oneSide&&b.left>=-half&&b.right<=half)||cornerMoveHidesGroup(group,width,height,shift);
}
// A broad passive component may use outboard decorative overscan while its
// authored anchor remains in the old canvas. Keep it atomic instead of peeling
// its bar/text children apart. The half-half-canvas span excludes small manual
// offsets and reticles; geometry cannot recover every author's placement intent.
inline int overscanComponentSide(const Group& g)noexcept {
 const auto& b=g.bounds;const float width=b.right-b.left,height=b.bottom-b.top;
 int side=authoredSide(g);
 if(!side){
  // Some lower-corner decorations extend toward the centre while remaining
  // wholly on one side. Admit only broad, shallow, bottom-aligned panels with
  // modest overscan. Their appearance is geometrically ambiguous with an
  // intentionally hand-placed panel; the normal tree/scene guards still apply.
  side=authoredSide(g,0);
  if(!side||width<320||width>500||height>80||b.bottom<280||b.bottom>310||
     b.left< -480||b.right>480)return 0;
 }
 if(width<200||width>800||height>300)return 0;
 if(side>0&&b.left<400&&b.right>400)return 1;
 if(side<0&&b.left< -400&&b.right> -400)return -1;
 return 0;
}
struct BottomCarrierGeometry {
 float left,right,width;
 // A native layer can supply a small corner canvas for inset icons or seats.
 // Keep the symmetric rounding margin for carriers ending just outside 800.
 int cornerSide()const noexcept {
  if(width>400)return 0;
  if(left>=-402&&left<=-360&&right<=40)return -1;
  if(right>=360&&right<=402&&left>=-40)return 1;
  return 0;
 }
};
// Gameplay corners and animated deployment plates share their lower vertical
// band. Each caller keeps its own horizontal admission rule.
inline bool readBottomCarrierGeometry(const float* parent,BottomCarrierGeometry& rect)noexcept {
 if(!parent)return false;
 for(unsigned i=0;i<4;++i)if(!hudmath::finiteFloat(parent[i]))return false;
 const float x=parent[0],y=parent[1],w=parent[2],h=parent[3],right=x+w,bottom=y+h;
 if(!hudmath::finiteFloat(right)||!hudmath::finiteFloat(bottom)||w<=0||h<=0||h>150||
    y<150||bottom<260||bottom>340)return false;
 rect={x,right,w};return true;
}
inline int cornerCanvasSide(const float* parent)noexcept {
 BottomCarrierGeometry rect{};
 return readBottomCarrierGeometry(parent,rect)?rect.cornerSide():0;
}
// Bounds of the typed Map target/reset rectangle before any rotation. The
// same geometry applies to live Map evidence and structural companion scans.
struct MiniMapGeometry {
 float x,y,w,h;
 double right()const noexcept {return double(x)+w;}
 double bottom()const noexcept {return double(y)+h;}
 double centerX()const noexcept {return double(x)+double(w)*.5;}
 double centerY()const noexcept {return double(y)+double(h)*.5;}
 bool valid()const noexcept {
  return hudmath::finiteFloat(x)&&hudmath::finiteFloat(y)&&hudmath::finiteFloat(w)&&hudmath::finiteFloat(h)&&
   w>0&&w<=400&&h>0&&h<=400;
 }
 int legacySide()const noexcept {
  if(!valid()||centerX()< -400||centerX()>400||centerY()< -300||centerY()>300)return 0;
  if(right()<=0&&centerX()<=-100)return -1;
  if(x>=0&&centerX()>=100)return 1;
  return 0;
 }
 int outboardSide(double half)const noexcept {
  if(!valid()||!std::isfinite(half)||half<=400||x< -half||right()>half||y< -300||bottom()>300)return 0;
  if(x< -400&&right()<=0)return -1;
  if(right()>400&&x>=0)return 1;
  return 0;
 }
 bool strictlyInside(const Bounds& b)const noexcept {
  return x>b.left&&right()<b.right&&y>b.top&&bottom()<b.bottom;
 }
};
inline int miniMapSide(float x,float y,float w,float h)noexcept {
 const MiniMapGeometry rect{x,y,w,h};
 const int side=rect.legacySide();
 return side&&x>=-400&&rect.right()<=400?side:0;
}
inline Result classifyEdge(const Group& g)noexcept {
 if(!g.closed)return {};
 if(g.fault||g.vertices<3)return {0,0,Reason::Invalid};
 if(!g.mappingEquivalent)return {0,0,Reason::MappingUnknown};
 const auto& b=g.bounds;
 if(!hudmath::finiteFloat(b.left)||!hudmath::finiteFloat(b.top)||!hudmath::finiteFloat(b.right)||!hudmath::finiteFloat(b.bottom))return {0,0,Reason::Invalid};
 // Only horizontal placement is being changed. A vertically overhanging
 // compass remains authored as-is; it does not establish a manual X fix.
 if(b.left< -400||b.right>400)return {0,0,Reason::ManualOrOverscan};
 const float extent=b.right-b.left;
 if(extent<=0||extent>320||b.bottom-b.top<=0||b.bottom-b.top>300||
    (b.left<100&&b.right> -100))return {0,0,Reason::BroadOrCentral};
 int side=0;
 // A side-authored group may intentionally keep a small border inset. Escape
 // uses 24/32 units for flags/frame; these retain that inset on the wide canvas.
 const float edgeMargin=40;
 if(b.right<=-100&&b.left+400<=edgeMargin)side=-1;
 if(b.left>=100&&400-b.right<=edgeMargin)side=1;
 return side?Result{side,0,Reason::Edge}:Result{0,0,Reason::NotNearEdge};
}
inline Result choose(const Group& g,float width,float height)noexcept {
 if(g.closed&&(!hudmath::finiteFloat(width)||!hudmath::finiteFloat(height)||width<=0||height<=0))return {0,0,Reason::Invalid};
 const auto edge=classifyEdge(g);
 if(!edge.side)return edge;
 Bf2oeHudLayout::Canvas canvas;
 if(!Bf2oeHudLayout::ViewportCanvas(width,height,0,0,canvas))return {0,0,Reason::Invalid};
 const float delta=float(Bf2oeHudLayout::EdgeNdcOffset(canvas));
 if(delta<=0)return {0,0,Reason::NotNearEdge};
 return {edge.side,edge.side*delta,Reason::Edge};
}
}
