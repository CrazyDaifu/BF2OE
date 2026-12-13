#pragma once
#include "transition_distance.hpp"
#include "display_mask_resolution.hpp"
#include "gpu_summary.hpp"
#include <cfloat>
namespace bf2oe_transition {
inline Bounds intersect(Bounds a,Bounds b){return {(std::max)(a.x0,b.x0),(std::max)(a.y0,b.y0),(std::min)(a.x1,b.x1),(std::min)(a.y1,b.y1)};}
inline bool inside(Bounds b,int x,int y){return x>=b.x0&&x<b.x1&&y>=b.y0&&y<b.y1;}
inline void ambiguous_floor(float value,float error,int& lo,int& hi){
    lo=int(std::floor(value));hi=lo;
    const float nearest=std::floor(value+.5f);
    if(std::fabs(value-nearest)<=error){lo=int(nearest)-1;hi=int(nearest);}
}
inline Image cpu_support(const uint8_t* pixels,unsigned w,unsigned h,unsigned divisor,Bounds clip,unsigned percent){
    Image fail;fail.reason="distance_cpu_invalid_source";
    if(!percent){fail.reason="distance_disabled";return fail;}
    if(!pixels||!w||!h||uint64_t(w)*h>4194304u||!bf2oe_display_mask::valid_divisor(divisor))return fail;
    Bounds b{int(w),int(h),0,0};
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){const auto v=pixels[size_t(y)*w+x];if(v>1)return fail;
        if(v){b.x0=(std::min)(b.x0,int(x));b.y0=(std::min)(b.y0,int(y));b.x1=(std::max)(b.x1,int(x+1));b.y1=(std::max)(b.y1,int(y+1));}}
    if(b.x0>=b.x1||b.y0>=b.y1){fail.reason="distance_cpu_empty_source";return fail;}
    const unsigned dw=bf2oe_display_mask::extent(w,divisor),dh=bf2oe_display_mask::extent(h,divisor);
    const int rx0=(std::max)(0,int(uint64_t(b.x0)*dw/w)-2),ry0=(std::max)(0,int(uint64_t(b.y0)*dh/h)-2);
    const int rx1=(std::min)(int(dw),int((uint64_t(b.x1)*dw+w-1)/w)+2),ry1=(std::min)(int(dh),int((uint64_t(b.y1)*dh+h-1)/h)+2);
    const int rw=rx1-rx0;std::vector<uint8_t> reduced(size_t(rw)*(ry1-ry0));
    for(int y=ry0;y<ry1;++y)for(int x=rx0;x<rx1;++x)reduced[size_t(y-ry0)*rw+x-rx0]=bf2oe_display_mask::covered(pixels,w,h,unsigned(x),unsigned(y),divisor)?1:0;
    const auto reducedAt=[&](int x,int y){return x>=rx0&&x<rx1&&y>=ry0&&y<ry1&&reduced[size_t(y-ry0)*rw+x-rx0]!=0;};
    const int pad=int(divisor)+2;
    const Bounds candidate=intersect(intersect({b.x0-pad,b.y0-pad,b.x1+pad,b.y1+pad},{0,0,int(w),int(h)}),clip);
    return build(candidate,percent,[&](int x,int y)->Pixel {
        const float px=(float(x)+.5f)/float(w)*float(dw),py=(float(y)+.5f)/float(h)*float(dh);
        const bool nominal=reducedAt(int(std::floor(px)),int(std::floor(py)));
        int lx,hx,ly,hy;ambiguous_floor(px,8*FLT_EPSILON*(std::fabs(px)+1),lx,hx);ambiguous_floor(py,8*FLT_EPSILON*(std::fabs(py)+1),ly,hy);
        bool safe=nominal;for(int sy=ly;safe&&sy<=hy;++sy)for(int sx=lx;sx<=hx;++sx)if(!reducedAt(sx,sy)){safe=false;break;}
        return {nominal,safe};
    });
}
inline Image summary_support(const gpu_summary::View& view,int scale,Bounds clip,unsigned percent){
    Image fail;fail.reason="distance_summary_rows_unavailable";
    if(!percent){fail.reason="distance_disabled";return fail;}
    if(!view.owner||!view.owner->eligible||view.serial!=view.owner->serial||view.owner->transitionRows.size()!=view.height||scale < -50||scale>50)return fail;
    const auto& rows=view.owner->transitionRows;
    const auto& b=view.bounds;const float cx=(b.x0+b.x1)*.5f,cy=(b.y0+b.y1)*.5f,factor=1.f+float(scale)*.01f,inv=1.f/factor;
    const Bounds raw{int(b.x0),int(b.y0),int(b.x1),int(b.y1)};
    const Bounds candidate=intersect(intersect({int(std::floor(cx+(float(b.x0)-cx)*factor))-3,int(std::floor(cy+(float(b.y0)-cy)*factor))-3,
        int(std::ceil(cx+(float(b.x1)-cx)*factor))+3,int(std::ceil(cy+(float(b.y1)-cy)*factor))+3},{0,0,int(view.width),int(view.height)}),clip);
    const auto at=[&](int x,int y){return inside(raw,x,y)&&rows[size_t(y)].count>0&&float(x)>=rows[size_t(y)].left&&float(x)<=rows[size_t(y)].right;};
    return build(candidate,percent,[&](int x,int y)->Pixel {
        const float tx=(float(x)+.5f-cx)*inv,ty=(float(y)+.5f-cy)*inv,qx=cx+tx,qy=cy+ty;
        const bool nominal=at(int(std::floor(qx)),int(std::floor(qy)));
        int lx,hx,ly,hy;ambiguous_floor(qx,8*FLT_EPSILON*(std::fabs(cx)+std::fabs(tx)+1),lx,hx);ambiguous_floor(qy,8*FLT_EPSILON*(std::fabs(cy)+std::fabs(ty)+1),ly,hy);
        bool safe=nominal;for(int sy=ly;safe&&sy<=hy;++sy)for(int sx=lx;sx<=hx;++sx)if(!at(sx,sy)){safe=false;break;}
        return {nominal,safe};
    });
}
}
