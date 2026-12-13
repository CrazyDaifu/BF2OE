#pragma once
#include "region_selection.hpp"
#include <algorithm>
#include <cmath>

namespace bf2oe_region {
// Adjusts only an already admitted component's composite mask. Original
// coverage, semantic admission, optical sampling center and native depth stay
// unchanged. Bounds use pixel edges; sampling tests destination pixel centers.
inline bool scale_mask(std::vector<std::uint8_t>& mask,std::uint32_t width,
        std::uint32_t height,const Bounds& selected,std::int32_t percent,
        const Bounds& clip) {
    if(!percent)return true; // Preserve the original 0% path byte for byte.
    if(percent < -50 || percent > 50 || !width || !height ||
       std::uint64_t(width)*height>MaxPixels || mask.size()!=std::uint64_t(width)*height ||
       selected.x0>=selected.x1 || selected.y0>=selected.y1 ||
       selected.x1>width || selected.y1>height || clip.x0>=clip.x1 ||
       clip.y0>=clip.y1 || clip.x1>width || clip.y1>height)return false;
    const double factor=1.0+double(percent)/100.0;
    const double cx=(double(selected.x0)+selected.x1)*.5;
    const double cy=(double(selected.y0)+selected.y1)*.5;
    const auto x0=(std::max)(double(clip.x0),std::floor(cx+(selected.x0-cx)*factor));
    const auto y0=(std::max)(double(clip.y0),std::floor(cy+(selected.y0-cy)*factor));
    const auto x1=(std::min)(double(clip.x1),std::ceil(cx+(selected.x1-cx)*factor));
    const auto y1=(std::min)(double(clip.y1),std::ceil(cy+(selected.y1-cy)*factor));
    std::vector<std::uint8_t> scaled(mask.size(),0);
    std::size_t area=0;
    for(auto y=std::int64_t(y0);y<std::int64_t(y1);++y){
        const auto sy=std::int64_t(std::floor(cy+(double(y)+.5-cy)/factor));
        if(sy<std::int64_t(selected.y0)||sy>=std::int64_t(selected.y1))continue;
        for(auto x=std::int64_t(x0);x<std::int64_t(x1);++x){
            const auto sx=std::int64_t(std::floor(cx+(double(x)+.5-cx)/factor));
            if(sx<std::int64_t(selected.x0)||sx>=std::int64_t(selected.x1))continue;
            if(mask[std::size_t(sy)*width+std::size_t(sx)]){
                scaled[std::size_t(y)*width+std::size_t(x)]=1;++area;
            }
        }
    }
    if(!area)return false;
    mask.swap(scaled);return true;
}
} // namespace bf2oe_region
