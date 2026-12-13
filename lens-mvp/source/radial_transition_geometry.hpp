#pragma once
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include "display_mask_resolution.hpp"
// SOURCE candidate. Full selected mask validation, never a GPU readback.
// Ellipse is centered at the EXISTING optical center (pixel-index coordinates).
namespace bf2oe_radial {
struct Shape { float radiusX=0,radiusY=0; bool valid=false; const char* reason="radial_disabled"; };
inline float closest(float center,float lo,float hi) {return center<lo?lo-center:center>hi?center-hi:0.f;}
inline Shape fit(const uint8_t* p,unsigned w,unsigned h,float cx,float cy,unsigned divisor,
                 float left,float top,float right,float bottom) {
    Shape s; s.reason="radial_invalid_input";
    if(!p||!w||!h||uint64_t(w)*h>4194304u||!std::isfinite(cx)||!std::isfinite(cy)||
       !bf2oe_display_mask::valid_divisor(divisor))return s;
    unsigned x0=w,y0=h,x1=0,y1=0;
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){const auto v=p[size_t(y)*w+x];
        if(v>1)return s;
        if(v){x0=(std::min)(x0,x);y0=(std::min)(y0,y);x1=(std::max)(x1,x+1);y1=(std::max)(y1,y+1);}}
    s.reason="radial_empty_small_or_offcenter";
    if(x1<=x0||y1<=y0)return s;
    const float rx=(x1-x0)*.5f,ry=(y1-y0)*.5f;
    if((std::min)(rx,ry)<16.f||(std::max)(rx,ry)>4.f*(std::min)(rx,ry)||
       std::fabs((x0+x1)*.5f-.5f-cx)>1.f||std::fabs((y0+y1)*.5f-.5f-cy)>1.f)return s;
    // Require every source pixel's membership to agree outside a 2 ORIGINAL
    // screen-pixel radial boundary band. This rejects holes, islands and cuts
    // into the interior; near-edge defects remain safe via the inset below.
    // The full binary/bbox scan above includes remote islands. Outside this
    // bbox+3 ROI all pixels are OFF and outside the candidate ellipse, since
    // the allowed optical-center offset is <=1 pixel. No sqrt is needed there.
    const unsigned vx0=x0>3?x0-3:0,vy0=y0>3?y0-3:0;
    const unsigned vx1=(std::min)(w,x1+3),vy1=(std::min)(h,y1+3);
    for(unsigned y=vy0;y<vy1;++y)for(unsigned x=vx0;x<vx1;++x){
        const float dx=x-cx,dy=y-cy,rho=std::sqrt(dx*dx/(rx*rx)+dy*dy/(ry*ry));
        const bool on=p[size_t(y)*w+x]!=0;
        if(on==(rho<=1.f))continue;
        const float error=rho>0.f?std::fabs(rho-1.f)*std::sqrt(dx*dx+dy*dy)/rho:(std::min)(rx,ry);
        if(error>2.f){s.reason="radial_nonellipse_or_occluded";return s;}
    }
    // Reject clipping rather than calling a clipped ellipse a valid boundary.
    if(cx-rx<left-.5f||cy-ry<top-.5f||cx+rx>right-.5f||cy+ry>bottom-.5f){s.reason="radial_clipped_domain";return s;}
    float inner=1.f;
    const unsigned dw=bf2oe_display_mask::extent(w,divisor),dh=bf2oe_display_mask::extent(h,divisor);
    // Only display cells intersecting bbox+3 can lower inner below 1.
    // Include an extra cell on each side to cover fractional POINT support.
    const unsigned dx0=unsigned(uint64_t(vx0)*dw/w),dy0=unsigned(uint64_t(vy0)*dh/h);
    const unsigned dx1=(std::min)(dw,unsigned((uint64_t(vx1)*dw+w-1)/w)+1);
    const unsigned dy1=(std::min)(dh,unsigned((uint64_t(vy1)*dh+h-1)/h)+1);
    for(unsigned y=dy0?dy0-1:0;y<dy1;++y)for(unsigned x=dx0?dx0-1:0;x<dx1;++x){
        if(bf2oe_display_mask::covered(p,w,h,x,y,divisor))continue;
        // Exact normalized POINT cell support, expressed in original pixels.
        const float dx=closest(cx,float(x)*w/dw-.5f,float(x+1)*w/dw-.5f)/rx;
        const float dy=closest(cy,float(y)*h/dh-.5f,float(y+1)*h/dh-.5f)/ry;
        inner=(std::min)(inner,std::sqrt(dx*dx+dy*dy));
    }
    // Small numerical inset ensures 1x at every displayed hard-mask boundary.
    inner=(std::max)(0.f,inner-0.01f/(std::min)(rx,ry));
    const float inset=(1.f-inner)*(std::max)(rx,ry);
    if(inner<=0.f||(std::min)(rx,ry)*inner<8.f||inset>3.f+2.828428f*divisor){s.reason="radial_excessive_display_inset";return s;}
    s.radiusX=rx*inner;s.radiusY=ry*inner;s.valid=true;s.reason="radial_validated_inset_ellipse";return s;
}
inline bool within(const Shape& s,float cx,float cy,float left,float top,float right,float bottom){
    return s.valid&&s.radiusX>0.f&&s.radiusY>0.f&&cx-s.radiusX>=left-.5f&&cy-s.radiusY>=top-.5f&&cx+s.radiusX<=right-.5f&&cy+s.radiusY<=bottom-.5f;
}
}
