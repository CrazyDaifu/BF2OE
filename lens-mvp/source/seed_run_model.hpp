#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// Initial-admission oracle only; never run this on steady GPU-follow frames.
// The output is a connected subset of the current seed component. It is not
// generally the whole component: caller requires exact equality at admission.
namespace seed_run_model {
struct Row { uint32_t left=0,right=0;bool valid=false; };
struct Bounds { uint32_t x0=0,y0=0,x1=0,y1=0; };
// The CPU flood already established one 4-connected component. It is
// exactly reproducible by the nearest-row GPU selector iff each of its rows
// is contiguous and contains the nearest covered pixel (ties go left).
// The crop covers every rasterized ID, including disconnected competitors.
inline bool matches_selected_rows(const std::vector<uint32_t>& image,const std::vector<uint8_t>& mask,
        uint32_t w,uint32_t h,uint32_t left,uint32_t top,uint32_t right,uint32_t bottom){
    if(!w||!h||left>=right||top>=bottom||image.size()!=uint64_t(w)*h||mask.size()!=image.size()||
       right>w||bottom>h||left>w/2||right<=w/2||top>h/2||bottom<=h/2||
       !mask[size_t(h/2)*w+w/2])return false;
    for(uint32_t y=top;y<bottom;++y){
        const size_t offset=size_t(y)*w;
        bool in=false,ended=false,any=false;
        uint32_t nearest=w,distance=w;
        for(uint32_t x=left;x<right;++x){
            const bool selected=mask[offset+x]!=0;
            if(selected&&ended)return false;
            ended|=in&&!selected;
            in=selected;any|=selected;
            if(image[offset+x]!=0xff010000u){if(selected)return false;continue;}
            const uint32_t delta=x>=w/2?x-w/2:w/2-x;
            if(delta<distance){distance=delta;nearest=x;}
        }
        if(any&&(nearest==w||!mask[offset+nearest]))return false;
    }
    return true;
}
struct Result { bool valid=false;std::vector<uint8_t> mask;std::vector<Row> rows;Bounds bounds{}; };
inline Result extract(const uint8_t* pixels,uint32_t w,uint32_t h,int seedX,int seedY){
    Result out;
    if(!pixels||!w||!h||uint64_t(w)*h>4194304u||seedX<0||seedY<0||uint32_t(seedX)>=w||uint32_t(seedY)>=h)return out;
    out.mask.assign(size_t(w)*h,0);out.rows.resize(h);out.bounds={w,h,0,0};
    for(uint32_t y=0;y<h;++y){
        int anchor=-1,best=0;
        for(uint32_t x=0;x<w;++x){const uint8_t v=pixels[size_t(y)*w+x];if(v>1)return out;if(!v)continue;
            const int dx=int(x)-seedX,distance=dx<0?-dx:dx;
            if(anchor<0||distance<best){anchor=int(x);best=distance;}}
        if(anchor<0)continue;
        uint32_t left=uint32_t(anchor),right=uint32_t(anchor)+1;
        while(left&&pixels[size_t(y)*w+left-1])--left;
        while(right<w&&pixels[size_t(y)*w+right])++right;
        out.rows[y]={left,right,true};
    }
    if(!pixels[size_t(seedY)*w+seedX])return out;
    auto overlaps=[&](uint32_t a,uint32_t b){const auto& x=out.rows[a];const auto& y=out.rows[b];return x.valid&&y.valid&&(std::max)(x.left,y.left)<(std::min)(x.right,y.right);};
    uint32_t top=uint32_t(seedY),bottom=uint32_t(seedY)+1;
    while(top&&overlaps(top-1,top))--top;
    while(bottom<h&&overlaps(bottom-1,bottom))++bottom;
    for(uint32_t y=top;y<bottom;++y){const Row& row=out.rows[y];
        out.bounds.x0=(std::min)(out.bounds.x0,row.left);out.bounds.x1=(std::max)(out.bounds.x1,row.right);
        for(uint32_t x=row.left;x<row.right;++x)out.mask[size_t(y)*w+x]=1;
    }
    out.bounds.y0=top;out.bounds.y1=bottom;out.valid=true;return out;
}
}
