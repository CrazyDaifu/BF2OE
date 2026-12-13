#pragma once
#include "region_selection.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
namespace bf2oe_scale_axis {
struct Map {
    std::vector<std::int32_t> x,y;
    bool prepare(std::uint32_t width,std::uint32_t height,const bf2oe_region::Bounds& selected,
                 int percent,const bf2oe_region::Bounds& clip) {
        x.clear();y.clear();
        if(percent < -50||percent>50||!width||!height||std::uint64_t(width)*height>bf2oe_region::MaxPixels||
           selected.x0>=selected.x1||selected.y0>=selected.y1||selected.x1>width||selected.y1>height||
           clip.x0>=clip.x1||clip.y0>=clip.y1||clip.x1>width||clip.y1>height)return false;
        try{x.assign(width,-1);y.assign(height,-1);}catch(...){x.clear();y.clear();return false;}
        if(!percent){for(std::uint32_t i=0;i<width;++i)x[i]=std::int32_t(i);for(std::uint32_t i=0;i<height;++i)y[i]=std::int32_t(i);return true;}
        // Keep the operation order identical to the production scale_mask oracle.
        const double factor=1.0+double(percent)/100.0;
        const double cx=(double(selected.x0)+selected.x1)*.5;
        const double cy=(double(selected.y0)+selected.y1)*.5;
        const auto x0=(std::max)(double(clip.x0),std::floor(cx+(selected.x0-cx)*factor));
        const auto y0=(std::max)(double(clip.y0),std::floor(cy+(selected.y0-cy)*factor));
        const auto x1=(std::min)(double(clip.x1),std::ceil(cx+(selected.x1-cx)*factor));
        const auto y1=(std::min)(double(clip.y1),std::ceil(cy+(selected.y1-cy)*factor));
        for(auto iy=std::int64_t(y0);iy<std::int64_t(y1);++iy){
            const auto sy=std::int64_t(std::floor(cy+(double(iy)+.5-cy)/factor));
            if(sy>=std::int64_t(selected.y0)&&sy<std::int64_t(selected.y1))y[std::size_t(iy)]=std::int32_t(sy);
        }
        for(auto ix=std::int64_t(x0);ix<std::int64_t(x1);++ix){
            const auto sx=std::int64_t(std::floor(cx+(double(ix)+.5-cx)/factor));
            if(sx>=std::int64_t(selected.x0)&&sx<std::int64_t(selected.x1))x[std::size_t(ix)]=std::int32_t(sx);
        }
        return true;
    }
};
} // namespace bf2oe_scale_axis
