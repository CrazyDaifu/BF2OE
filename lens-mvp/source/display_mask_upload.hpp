#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>
#include "display_mask_resolution.hpp"

// Standalone source candidate. Prepare before LockRect, then fill without allocation.
// Source bytes must remain unchanged between prepare and fill (same render thread).
namespace bf2oe_display_upload {
enum class Status { ready, invalid_input, nonbinary, empty, allocation_failed, invalid_output };
enum class Path { direct, dense_original, sparse };
struct Bounds { uint32_t x0=0,y0=0,x1=0,y1=0; };
struct Interval { uint32_t first,last; };
class Plan {
    const uint8_t* pixels_=nullptr;
    uint32_t width_=0,height_=0,divisor_=0,dw_=0,dh_=0;
    Bounds bounds_{};
    size_t area_=0;
    uint32_t x0_=0,x1_=0,y0_=0,y1_=0;
    std::vector<Interval> xs_,ys_;
    Path path_=Path::direct;
    bool ready_=false;
public:
    uint32_t width() const noexcept {return dw_;}
    uint32_t height() const noexcept {return dh_;}
    Bounds footprint() const noexcept {return bounds_;}
    size_t source_area() const noexcept {return area_;}
    Path path() const noexcept {return path_;}
    Status prepare(const uint8_t* pixels,size_t bytes,uint32_t w,uint32_t h,uint32_t divisor) noexcept {
        ready_=false;pixels_=nullptr;area_=0;xs_.clear();ys_.clear();
        width_=height_=divisor_=dw_=dh_=0;bounds_={};x0_=x1_=y0_=y1_=0;
        if(!pixels||!w||!h||!bf2oe_display_mask::valid_divisor(divisor)||
           uint64_t(w)*h>4194304u||bytes!=uint64_t(w)*h)return Status::invalid_input;
        Bounds b{w,h,0,0};size_t area=0;
        // Whole source scan is mandatory: distant islands and malformed bytes count.
        for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x){const auto v=pixels[size_t(y)*w+x];
            if(v>1)return Status::nonbinary;
            if(v){++area;if(x<b.x0)b.x0=x;if(y<b.y0)b.y0=y;if(x+1>b.x1)b.x1=x+1;if(y+1>b.y1)b.y1=y+1;}}
        if(!area)return Status::empty;
        const uint32_t dw=bf2oe_display_mask::extent(w,divisor),dh=bf2oe_display_mask::extent(h,divisor);
        Path path=Path::direct;
        if(divisor!=1){
            // Conservative policy: do not introduce a new dense-mask hot loop.
            // Bbox >= half the source frame keeps the original implementation.
            path=uint64_t(b.x1-b.x0)*(b.y1-b.y0)*2>=uint64_t(w)*h?Path::dense_original:Path::sparse;
            if(path==Path::sparse){
                try {xs_.resize(dw);ys_.resize(dh);}catch(...){xs_.clear();ys_.clear();return Status::allocation_failed;}
                x0_=dw;y0_=dh;
                for(uint32_t x=0;x<dw;++x){xs_[x]={bf2oe_display_mask::begin(x,w,dw),bf2oe_display_mask::end(x,w,dw)};
                    if(xs_[x].first>=b.x0&&xs_[x].last<=b.x1){if(x<x0_)x0_=x;x1_=x+1;}}
                for(uint32_t y=0;y<dh;++y){ys_[y]={bf2oe_display_mask::begin(y,h,dh),bf2oe_display_mask::end(y,h,dh)};
                    if(ys_[y].first>=b.y0&&ys_[y].last<=b.y1){if(y<y0_)y0_=y;y1_=y+1;}}
            }
        }
        pixels_=pixels;width_=w;height_=h;divisor_=divisor;dw_=dw;dh_=dh;bounds_=b;area_=area;path_=path;ready_=true;
        return Status::ready;
    }
    Status fill(void* output,size_t outputBytes,size_t pitch,size_t& displayArea) const noexcept {
        displayArea=0;
        if(!ready_||!output)return Status::invalid_output;
        const size_t rowBytes=size_t(dw_)*sizeof(uint32_t),maxSize=(std::numeric_limits<size_t>::max)();
        if(pitch<rowBytes||pitch%alignof(uint32_t)||reinterpret_cast<uintptr_t>(output)%alignof(uint32_t)||
           (dh_>1&&pitch>(maxSize-rowBytes)/(dh_-1))||outputBytes<size_t(dh_-1)*pitch+rowBytes)return Status::invalid_output;
        auto* base=static_cast<uint8_t*>(output);
        const auto* pixels=pixels_;const uint32_t w=width_,h=height_,dw=dw_,dh=dh_,divisor=divisor_;
        if(path_==Path::direct){
            for(uint32_t y=0;y<dh;++y){auto* row=reinterpret_cast<uint32_t*>(base+size_t(y)*pitch);
                for(uint32_t x=0;x<dw;++x){const bool on=pixels[size_t(y)*w+x]!=0;
                    row[x]=on?0xffffffffu:0;displayArea+=on?1:0;}}
        }else if(path_==Path::dense_original){
            for(uint32_t y=0;y<dh;++y){auto* row=reinterpret_cast<uint32_t*>(base+size_t(y)*pitch);
                for(uint32_t x=0;x<dw;++x){const bool on=bf2oe_display_mask::covered(pixels,w,h,x,y,divisor);
                    row[x]=on?0xffffffffu:0;displayArea+=on?1:0;}}
        }else{
            // Do not overwrite D3D row padding. Empty reduced mask remains valid
            // mathematical output; caller preserves existing original-path fallback.
            for(uint32_t y=0;y<dh_;++y)std::memset(base+size_t(y)*pitch,0,rowBytes);
            for(uint32_t y=y0_;y<y1_;++y){auto* row=reinterpret_cast<uint32_t*>(base+size_t(y)*pitch);
                for(uint32_t x=x0_;x<x1_;++x){bool on=true;
                    for(uint32_t sy=ys_[y].first;on&&sy<ys_[y].last;++sy){const auto* src=pixels_+size_t(sy)*width_;
                        for(uint32_t sx=xs_[x].first;sx<xs_[x].last;++sx)if(src[sx]!=1){on=false;break;}}
                    row[x]=on?0xffffffffu:0;displayArea+=on?1:0;}}
        }
        return Status::ready;
    }
};
}
