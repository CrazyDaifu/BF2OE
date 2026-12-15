#pragma once
#include "region_selection.hpp"

// Candidate state and closed-region selection are the runtime policy. File
// hashes, image dumps and JSON export are deliberately separate from this path.
struct MaskDrawRecord {
    UINT id = 0;
    // K1 is the existing accepted shader path. Material metadata only admits
    // additional variants and must not narrow that path.
    bool legacyK1 = false;
    bool independentDepth = false, sampledTexture0 = false;
    uintptr_t vertexBuffer=0,indexBuffer=0,vertexShader=0,pixelShader=0;
    coverage::DrawArgs draw;
    DWORD blend = 0, alphaTest = 0, zwrite = 0, cull = 0;
    D3DVIEWPORT9 viewport{};
    D3DVERTEXBUFFER_DESC vb{};
    D3DINDEXBUFFER_DESC ib{};
    UINT offset = 0, stride = 0;
    float projection[16]{};
};
static bf2oe_region::Result select_mask_region(const coverage::Image& image,const D3DVIEWPORT9& viewport,const bf2oe_region::AimPoint* previous=nullptr,const bf2oe_region::Bounds* search=nullptr) {
    bf2oe_region::Result rejected;rejected.reason=bf2oe_region::RejectReason::InvalidDimensions;
    if(!viewport.Width||!viewport.Height||uint64_t(viewport.X)+viewport.Width>image.width||
       uint64_t(viewport.Y)+viewport.Height>image.height||image.argb.size()!=uint64_t(image.width)*image.height)return rejected;
    const size_t offset=size_t(viewport.Y)*image.width+viewport.X;
    const bf2oe_region::ImageView view{reinterpret_cast<const uint8_t*>(image.argb.data()+offset),
        (image.argb.size()-offset)*4,viewport.Width,viewport.Height,size_t(image.width)*4};
    auto region=bf2oe_region::select_region(view,{int32_t(viewport.Width/2),int32_t(viewport.Height/2)});
    if(region.reason==bf2oe_region::RejectReason::SeedEmpty&&(previous||search)){
        bf2oe_region::AimPoint seed{-1,-1};
        if(previous&&previous->x>=int(viewport.X)&&previous->y>=int(viewport.Y)&&
           UINT(previous->x)-viewport.X<viewport.Width&&UINT(previous->y)-viewport.Y<viewport.Height&&
           bf2oe_region::detail::pixel_id(view,UINT(previous->x)-viewport.X,UINT(previous->y)-viewport.Y)==1)
            seed={previous->x-int(viewport.X),previous->y-int(viewport.Y)};
        if(seed.x<0&&search&&search->x0>=viewport.X&&search->x1<=viewport.X+viewport.Width&&
           search->y0>=viewport.Y&&search->y1<=viewport.Y+viewport.Height){
            for(UINT y=search->y0;y<search->y1&&seed.x<0;++y)for(UINT x=search->x0;x<search->x1;++x){
                if(bf2oe_region::detail::pixel_id(view,x-viewport.X,y-viewport.Y)==1){
                    seed={int(x-viewport.X),int(y-viewport.Y)};break;
                }
            }
        }
        if(seed.x>=0){
            auto tracked=bf2oe_region::select_region(view,seed);
            if(tracked.eligible_region()&&tracked.id==1){
                // Never transfer the lock to one of multiple visible islands.
                for(UINT y=0;y<viewport.Height;++y)for(UINT x=0;x<viewport.Width;++x){
                    const auto id=bf2oe_region::detail::pixel_id(view,x,y);
                    if(id!=unsigned(tracked.mask[size_t(y)*viewport.Width+x]!=0))return region;
                }
                region=std::move(tracked);
            }
        }
    }
    if(region.area){region.centroid_x+=viewport.X;region.centroid_y+=viewport.Y;
        region.bounds.x0+=viewport.X;region.bounds.x1+=viewport.X;region.bounds.y0+=viewport.Y;region.bounds.y1+=viewport.Y;}
    // A full-image viewport already has an image-coordinate mask; keep it directly.
    if(!region.mask.empty()&&(viewport.X||viewport.Y||viewport.Width!=image.width||viewport.Height!=image.height)){
        std::vector<uint8_t> full(image.argb.size(),0);
        for(UINT y=0;y<viewport.Height;++y)memcpy(full.data()+size_t(y+viewport.Y)*image.width+viewport.X,
            region.mask.data()+size_t(y)*viewport.Width,viewport.Width);
        region.mask.swap(full);
    }
    return region;
}
