#pragma once
#include "../../../../native/widescreen_hud/layout_policy.hpp"
#include "finite_float.hpp"
#include <cmath>
#include <cstring>
namespace hudlayoutplan {
// One immutable viewport for one outer canonical HUD traversal. No engine
// pointers, cached nodes or inferred placement authority live in this kernel.
struct Viewport {
 float width=0,height=0,edge=0,edgeNdcOffset=0;double centeredNdcScaleX=0;bool valid=false;
 static Viewport make(float w,float h)noexcept {
  Viewport out;Bf2oeHudLayout::Canvas c;
  if(!Bf2oeHudLayout::ViewportCanvas(w,h,0,0,c))return out;
  out.width=w;out.height=h;out.edge=float(c.edgeDelta);
  out.edgeNdcOffset=float(Bf2oeHudLayout::EdgeNdcOffset(c));
  out.centeredNdcScaleX=Bf2oeHudLayout::CenteredNdcScaleX(c);out.valid=true;return out;
 }
};
enum class Mapping { Stretch, Centered, Left, Right };
// A value-only canvas decision shared by native parent placement and draw rows.
// Classification/ownership stays with the current topology and upload receipts.
struct CanvasPlan {
 Viewport viewport{};Mapping mapping=Mapping::Centered;float logicalShift=0;bool valid=false;
 static CanvasPlan resolve(const Viewport& viewport,Mapping mapping)noexcept {
  CanvasPlan out;if(!viewport.valid)return out;
  int side=0;
  switch(mapping){case Mapping::Stretch:case Mapping::Centered:break;
   case Mapping::Left:side=-1;break;case Mapping::Right:side=1;break;default:return out;}
  out.viewport=viewport;out.mapping=mapping;
  if(side&&viewport.edge>0)out.logicalShift=side*viewport.edge;
  out.valid=true;return out;
 }
 template<class Matrix> void projectRows(Matrix& rows,float worldSignX)const noexcept {
  // Stretch retains the authenticated native source, including its orientation.
  // Edge placement is applied once by the group's parent owner, not again here.
  if(mapping!=Mapping::Stretch)
   rows[0]={float(double(worldSignX)*viewport.centeredNdcScaleX),0,0,0};
 }
 template<class Matrix> void alignNativeHalfPixel(Matrix& rows)const noexcept {
  rows[0][3]=rows[0][0]*.5f-1.f/viewport.width;
  rows[1][3]=rows[1][1]*.5f+1.f/viewport.height;
 }
};
struct Placement {
 float source[5]{},resolved[5]{},shift=0;CanvasPlan plan{};bool valid=false;
 static Placement resolve(const float* parent,int side,const Viewport& viewport)noexcept {
  Placement out;if(!parent||!viewport.valid||(side!=-1&&side!=0&&side!=1))return out;
  for(unsigned i=0;i<4;++i)if(!hudmath::finiteFloat(parent[i]))return out;
  out.plan=CanvasPlan::resolve(viewport,side<0?Mapping::Left:side>0?Mapping::Right:Mapping::Centered);
  if(!out.plan.valid)return out;
  std::memcpy(out.source,parent,20);std::memcpy(out.resolved,parent,20);
  // Side admission belongs to the caller. The kernel does not classify a MOD
  // or recover author intent. A non-wide canvas retains the source unchanged.
  out.shift=out.plan.logicalShift;out.resolved[0]+=out.shift;
  if(!hudmath::finiteFloat(out.resolved[0]))return Placement{};
  out.valid=true;return out;
 }
 void addOffsetX(float offset)noexcept {
  if(!valid)return;
  shift+=offset;resolved[0]+=offset;
  valid=hudmath::finiteFloat(shift)&&hudmath::finiteFloat(resolved[0]);
 }
};
}
