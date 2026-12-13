#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <vector>
#include "coverage.hpp"
#include "glass_bounds.hpp"
#include "component_extent_policy.hpp"
#include "gpu_summary_first_shader.hpp"
#include "gpu_summary_merge_shader.hpp"

// A conservative CURRENT-raster optimization for the existing K1 selector.
// Each row is reduced on the GPU to min x, max x, count, malformed count.
// Only a single row-convex, 4-connected, hole-free interior component qualifies.
// More general silhouettes fall back to the complete existing CPU selector.
// No cross-frame screen mask, material admission, or geometry identity cache.
namespace gpu_summary {
struct Context;
struct View {
    const Context* owner=nullptr;
    uint64_t serial=0;
    IDirect3DTexture9* texture=nullptr;
    UINT width=0,height=0;
    bf2oe_region::Bounds bounds{};
};
// A centered, successful draw supplies size only. No position or old pixels.
struct ApertureSize {
    UINT width=0,height=0,area=0,level=0;
    bool matches(const bf2oe_region::Result& r,UINT w,UINT h) const {
        const auto& b=r.bounds;
        const auto similar=[](UINT actual,UINT prior){
            return prior&&4ull*actual>=3ull*prior&&4ull*actual<=5ull*prior;
        };
        // Compare doubled centers. Allow one diameter of motion
        // on each axis and reject small slivers left by partial occlusion.
        const auto nearAxis=[](UINT lo,UINT hi,UINT extent,UINT span){
            const UINT mid=lo+hi;
            return (mid>extent?mid-extent:extent-mid)<=2ull*span;
        };
        return similar(b.x1-b.x0,width)&&similar(b.y1-b.y0,height)&&similar(r.area,area)&&
            nearAxis(b.x0,b.x1,w,width)&&nearAxis(b.y0,b.y1,h,height);
    }
};
struct Result {
    IDirect3DTexture9* glassBounds=nullptr; // Current GPU decision, possibly empty.
    std::uint64_t readStart=0,readEnd=0,copyEnd=0;
    bool rowReadback=false,reacquired=false,splitRows=false,wholeRuns=false;
    bool eligible=false,restored=true;
    bool provenSeedEmpty=false,provenTooWide=false;
    bf2oe_region::Bounds fallbackCrop{};
    UINT fallbackPixels=0;
    HRESULT hr=S_FALSE;
    const char* stage="not_started";
    bf2oe_region::Result region; // Metadata only; CPU mask deliberately empty.
    View view;
};
struct Row { float left,right,count,bad; };
inline bool excludes_seed(const Row& row,UINT width){
    if(row.bad!=0.f)return false;
    if(row.count==0.f)return true;
    // Exact ID1 min/max. A hole inside the interval still needs CPU selection.
    const UINT center=width/2;
    return row.count>0.f&&row.left>=0.f&&row.left<=row.right&&row.right<width&&
        (center<row.left||center>row.right);
}
// A completely filled interval containing the seed is a lower bound on the
// selected component width, including when other rows have holes or islands.
inline bool seed_run_too_wide(const Row& row,UINT w,UINT h,unsigned percent){
    if(row.bad!=0||!(row.left>=0&&row.left<=w/2&&row.right>=w/2&&row.right<w)||
       std::floor(row.left)!=row.left||std::floor(row.right)!=row.right||
       row.count!=row.right-row.left+1)return false;
    return !bf2oe_component_extent::extent_allows(
        {UINT(row.left),0,UINT(row.right)+1,1},{0,0,w,h},percent);
}
struct Context {
    struct Level {coverage::Ref<IDirect3DTexture9> texture;coverage::Ref<IDirect3DSurface9> surface;UINT width=0;};
    GlassBounds glass;
    std::vector<Level*> levels;
    std::vector<Row> transitionRows; // Only retained on explicitly enabled transition refresh.
    coverage::Ref<IDirect3DSurface9> system,cropTarget,cropSystem;
    UINT cropWidth=0,cropHeight=0;
    coverage::Ref<IDirect3DPixelShader9> first,merge;
    coverage::Ref<IDirect3DTexture9> source;
    coverage::Ref<IDirect3DStateBlock9> state;
    IDirect3DDevice9* device=nullptr;
    UINT width=0,height=0;uint64_t serial=0;
    bool eligible=false;bf2oe_region::Bounds bounds{};
    Context()=default;Context(const Context&)=delete;Context& operator=(const Context&)=delete;
    ~Context(){reset_all();}
    void invalidate(){++serial;eligible=false;source.reset();transitionRows.clear();}
    void reset_default(){invalidate();state.reset();glass.reset();for(auto* p:levels)delete p;levels.clear();system.reset();cropTarget.reset();cropSystem.reset();cropWidth=cropHeight=0;width=height=0;device=nullptr;}
    void reset_all(){reset_default();glass.shader.reset();first.reset();merge.reset();}
};
inline bool valid(const View& v,IDirect3DDevice9* d){
    return v.owner&&v.owner->eligible&&v.serial==v.owner->serial&&v.owner->device==d&&
        v.texture&&v.texture==v.owner->source.p&&v.width==v.owner->width&&v.height==v.owner->height&&
        !std::memcmp(&v.bounds,&v.owner->bounds,sizeof(v.bounds));
}
inline bf2oe_region::Result prove(const std::vector<Row>& rows,UINT width,UINT height,const bf2oe_region::AimPoint* previousSeed=nullptr,const bf2oe_region::Bounds* search=nullptr){
    bf2oe_region::Result r;r.reason=bf2oe_region::RejectReason::SeedEmpty;
    if(!width||!height||rows.size()!=height||uint64_t(width)*height>bf2oe_region::MaxPixels)return r;
    bool started=false,ended=false,nearLast=false;int priorL=0,priorR=-1;uint64_t sx=0,sy=0;
    r.bounds={width,height,0,0};
    for(UINT y=0;y<height;++y){const Row& row=rows[y];
        if(!std::isfinite(row.left)||!std::isfinite(row.right)||!std::isfinite(row.count)||
           row.bad!=0||row.count<0||row.count>width||std::floor(row.count)!=row.count)return r;
        if(row.count==0){if(started)ended=true;continue;}
        if(ended||row.left<0||row.left>=width||row.right<0||row.right>=width)return r;
        const int l=int(row.left),rr=int(row.right);
        if(row.left!=l||row.right!=rr||l<=0||rr>=int(width)-1||rr<l||row.count!=rr-l+1||y==0||y+1==height)return r;
        if(started&&(l>priorR||rr<priorL))return r;
        if(search&&y>=search->y0&&y<search->y1&&unsigned(rr)>=search->x0&&unsigned(l)<search->x1)nearLast=true;
        started=true;priorL=l;priorR=rr;r.area+=UINT(row.count);
        sx+=(uint64_t(l)+rr)*UINT(row.count);sy+=uint64_t(y)*UINT(row.count);
        r.bounds.x0=(std::min)(r.bounds.x0,UINT(l));r.bounds.x1=(std::max)(r.bounds.x1,UINT(rr+1));
        r.bounds.y0=(std::min)(r.bounds.y0,y);r.bounds.y1=y+1;
    }
    if(!started||r.area<4||r.bounds.x1-r.bounds.x0<2||r.bounds.y1-r.bounds.y0<2)return r;
    const auto contains=[&](UINT x,UINT y){const auto& row=rows[y];return row.count>0&&x>=row.left&&x<=row.right;};
    if(!nearLast&&!contains(width/2,height/2)&&!(previousSeed&&UINT(previousSeed->x)<width&&UINT(previousSeed->y)<height&&
        contains(UINT(previousSeed->x),UINT(previousSeed->y))))return r;
    r.id=1;r.centroid_x=double(sx)*.5/r.area+.5;r.centroid_y=double(sy)/r.area+.5;
    r.reason=bf2oe_region::RejectReason::None;return r;
}
// Up to two exact runs per scanline. Contract each run to a vertex.
// A single connected tree has no enclosed hole. Reject corner contact just
// as the CPU pixel-union selector does. Nothing here fills a missing pixel.
inline bf2oe_region::Result prove_whole_runs(const std::vector<Row>& rows,UINT w,UINT h){
    if(!w||!h||rows.size()!=h)return {};
    bf2oe_region::Result result;
    result.bounds={w,h,0,0};
    Row previous[2]{};
    unsigned before=0;
    bool linked=false,center=false,ended=false;
    uint64_t sx=0,sy=0;
    for(UINT y=0;y<h;++y){
        const Row& row=rows[y];
        if(!std::isfinite(row.bad)||row.bad>0||!std::isfinite(row.count)||row.count<0||
           row.count>w||std::floor(row.count)!=row.count)return {};
        if(!row.count){if(result.area)ended=true;continue;}
        if(ended||!y||y+1==h||!(row.left>=1&&row.right<w-1&&row.left<=row.right)||
           std::floor(row.left)!=row.left||std::floor(row.right)!=row.right)return {};
        Row now[2]{row,{}};
        unsigned count=1;
        const float gap=row.right-row.left+1-row.count;
        if(row.bad<0){
            const float x=-1-row.bad;
            if(!(x>row.left&&gap>0&&x+gap<=row.right&&std::floor(x)==x))return {};
            now[0]={row.left,x-1,x-row.left,0};
            now[1]={x+gap,row.right,row.right-x-gap+1,0};
            count=2;
        }else if(gap!=0)return {};
        unsigned parent[4]{0,linked?0u:1u,2,3};
        auto root=[&](unsigned i){while(parent[i]!=i)i=parent[i];return i;};
        for(unsigned i=0;i<before;++i)for(unsigned k=0;k<count;++k){
            const float lo=(std::max)(previous[i].left,now[k].left);
            const float hi=(std::min)(previous[i].right,now[k].right);
            if(lo==hi+1)return {};
            if(lo>hi)continue;
            const unsigned a=root(i),b=root(2+k);
            if(a==b)return {};
            parent[a]=b;
        }
        for(unsigned i=0;i<before;++i)if(root(i)<2)return {};
        linked=count==2&&root(2)==root(3);
        before=count;
        for(unsigned i=0;i<count;++i){
            previous[i]=now[i];
            const auto left=UINT(now[i].left),right=UINT(now[i].right),n=right-left+1;
            if(y==h/2&&left<=w/2&&w/2<=right)center=true;
            result.area+=n;sx+=uint64_t(left+right)*n;sy+=uint64_t(y)*n;
        }
        auto& b=result.bounds;
        b.x0=(std::min)(b.x0,UINT(row.left));b.x1=(std::max)(b.x1,UINT(row.right)+1);
        b.y0=(std::min)(b.y0,y);b.y1=y+1;
    }
    if(!center||(before==2&&!linked)||result.area<4||
       result.bounds.x1-result.bounds.x0<2||result.bounds.y1-result.bounds.y0<2)return {};
    result.id=1;result.reason=bf2oe_region::RejectReason::None;
    result.centroid_x=double(sx)*.5/result.area+.5;result.centroid_y=double(sy)/result.area+.5;
    return result;
}
// Accept only a row-convex center component. Prove that each discarded
// run is disconnected on both neighbouring rows. Other shapes keep CPU flood.
inline bf2oe_region::Result prove_split(std::vector<Row>& rows,UINT width,UINT height){
    bool split=false,valid=true;
    Row previous{},other{};
    const float aim=float(width/2);
    auto touches=[](const Row& a,const Row& b){
        return a.count&&b.count&&a.left<=b.right&&b.left<=a.right;
    };
    for(auto& r:rows){
        Row discard{};
        if(r.bad<0){
            const float gap=-1-r.bad,missing=r.right-r.left+1-r.count;
            if(!(gap>r.left&&gap+missing<=r.right&&missing>0&&std::floor(gap)==gap))return {};
            const Row a{r.left,gap-1,gap-r.left,0};
            const Row b{gap+missing,r.right,r.right-gap-missing+1,0};
            const bool left=aim-a.right<=b.left-aim;
            r=left?a:b;discard=left?b:a;split=true;
        }
        if(touches(previous,discard)||touches(other,r))valid=false;
        previous=r;other=discard;
    }
    if(!valid||!split)return {};
    return prove(rows,width,height);
}
// Min/max for every clean row encloses ALL current non-background IDs. A
// zero-filled exterior therefore gives the same CPU selector input semantics,
// including viewport edges, holes and disconnected islands.
inline bf2oe_region::Bounds coverage_bounds(const std::vector<Row>& rows,UINT w,UINT h,UINT& pixels){
    UINT count=0;
    bf2oe_region::Bounds b{w,h,0,0};
    for(UINT y=0;y<h;++y){
        const Row& row=rows[y];
        if(row.bad!=0||!(row.count>=0&&row.count<=w)||std::floor(row.count)!=row.count)return {};
        if(!row.count)continue;
        if(!(0<=row.left&&row.left<=row.right&&row.right<w)||row.count>row.right-row.left+1||
           std::floor(row.left)!=row.left||std::floor(row.right)!=row.right)return {};
        count+=UINT(row.count);
        b.x0=(std::min)(b.x0,UINT(row.left));b.x1=(std::max)(b.x1,UINT(row.right)+1);
        b.y0=(std::min)(b.y0,y);b.y1=y+1;
    }
    pixels=count;
    return b;
}
inline bool read_crop(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,
                      bf2oe_region::Bounds b,coverage::Image& image){
    if(!d||d!=ctx.device||!source||b.x0>=b.x1||b.y0>=b.y1||b.x1>ctx.width||b.y1>ctx.height)return false;
    const UINT w=b.x1-b.x0,h=b.y1-b.y0;
    // Reuse power-of-two surfaces across sway, without reading a near-full RT.
    auto bucket=[](UINT n){UINT r=1;while(r<n)r*=2;return r;};
    const UINT rw=bucket(w),rh=bucket(h);
    if(uint64_t(rw)*rh*2>=uint64_t(ctx.width)*ctx.height)return false;
    if(ctx.cropWidth!=rw||ctx.cropHeight!=rh){
        ctx.cropWidth=ctx.cropHeight=0;
        if(FAILED(d->CreateRenderTarget(rw,rh,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,ctx.cropTarget.out(),nullptr))||
           FAILED(d->CreateOffscreenPlainSurface(rw,rh,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,ctx.cropSystem.out(),nullptr)))return false;
        ctx.cropWidth=rw;ctx.cropHeight=rh;
    }
    coverage::Ref<IDirect3DSurface9> src;
    const RECT sourceRect{LONG(b.x0),LONG(b.y0),LONG(b.x1),LONG(b.y1)},destRect{0,0,LONG(w),LONG(h)};
    if(FAILED(source->GetSurfaceLevel(0,src.out()))||
       FAILED(d->StretchRect(src.p,&sourceRect,ctx.cropTarget.p,&destRect,D3DTEXF_NONE))||
       FAILED(d->GetRenderTargetData(ctx.cropTarget.p,ctx.cropSystem.p)))return false;
    try{image.argb.assign(size_t(ctx.width)*ctx.height,0);}
    catch(const std::bad_alloc&){return false;}
    D3DLOCKED_RECT locked{};
    if(FAILED(ctx.cropSystem.p->LockRect(&locked,nullptr,D3DLOCK_READONLY)))return false;
    for(UINT y=0;y<h;++y)std::memcpy(image.argb.data()+size_t(b.y0+y)*ctx.width+b.x0,
        static_cast<const BYTE*>(locked.pBits)+size_t(y)*locked.Pitch,size_t(w)*4);
    if(FAILED(ctx.cropSystem.p->UnlockRect()))return false;
    image.width=ctx.width;image.height=ctx.height;return true;
}
// Preflight/unsupported/resource errors are recoverable. A failed restoration
// is distinguished by restored=false; the caller must disable, not fall back.
inline Result evaluate(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,const D3DVIEWPORT9& viewport,bool retainTransitionRows=false,unsigned maximumExtentPercent=0,const bf2oe_region::AimPoint* previousSeed=nullptr,const bf2oe_region::Bounds* search=nullptr,const ApertureSize* prior=nullptr,const GlassKey* glassKey=nullptr,unsigned glassLevel=0,bool allowPrior=false,bool warmup=false,bool transient=false,bool splitProof=false){
    Result out;ctx.invalidate();auto check=[&](HRESULT h,const char* s){if(FAILED(h)){out.hr=h;out.stage=s;return false;}return true;};
    if(!d||!source){out.hr=E_INVALIDARG;out.stage="summary_input";return out;}
    coverage::Ref<IDirect3DSurface9> input,targets[4],depth;coverage::Ref<IDirect3D9> api;auto& state=ctx.state;
    D3DSURFACE_DESC desc{},native{},dd{};D3DCAPS9 caps{};D3DVIEWPORT9 savedViewport{};RECT savedScissor{};float savedC0[4]{};
    if(!check(source->GetSurfaceLevel(0,input.out()),"summary_source_surface")||
       !check(input.p->GetDesc(&desc),"summary_source_desc")||!check(d->GetDeviceCaps(&caps),"summary_caps"))return out;
    if(!desc.Width||!desc.Height||uint64_t(desc.Width)*desc.Height>bf2oe_region::MaxPixels||desc.Format!=D3DFMT_A8R8G8B8||
       desc.MultiSampleType!=D3DMULTISAMPLE_NONE||viewport.X||viewport.Y||viewport.Width!=desc.Width||viewport.Height!=desc.Height){out.stage="summary_full_viewport_only";return out;}
    const UINT slots=(std::min)(4u,UINT(caps.NumSimultaneousRTs));if(!slots){out.stage="summary_no_target_slots";return out;}
    for(UINT i=0;i<slots;++i){HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"summary_get_target"))return out;}
    HRESULT h=d->GetDepthStencilSurface(depth.out());if(h!=D3DERR_NOTFOUND&&!check(h,"summary_get_depth"))return out;
    if(!targets[0].p||!check(targets[0].p->GetDesc(&native),"summary_native_desc"))return out;
    if((!warmup&&(native.Width!=desc.Width||native.Height!=desc.Height))||native.MultiSampleType!=D3DMULTISAMPLE_NONE){out.stage="summary_native_domain";return out;}
    // Keep the original depth bound throughout. No SetDS call is made here.
    if(depth.p){if(!check(depth.p->GetDesc(&dd),"summary_depth_desc"))return out;
        if(dd.Width<desc.Width||dd.Height<desc.Height||dd.MultiSampleType!=D3DMULTISAMPLE_NONE){out.stage="summary_depth_domain";return out;}}
    D3DDEVICE_CREATION_PARAMETERS creation{};D3DDISPLAYMODE display{};
    if(!check(d->GetDirect3D(api.out()),"summary_api")||!check(d->GetCreationParameters(&creation),"summary_creation")||
       !check(api.p->GetAdapterDisplayMode(creation.AdapterOrdinal,&display),"summary_adapter"))return out;
    h=api.p->CheckDeviceFormat(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DUSAGE_RENDERTARGET,D3DRTYPE_TEXTURE,D3DFMT_A32B32G32R32F);
    if(!check(h,"summary_float_target_support"))return out;
    if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A32B32G32R32F,dd.Format),"summary_float_depth_match"))return out;
    if(ctx.device&&ctx.device!=d)ctx.reset_all();
    if(ctx.width!=desc.Width||ctx.height!=desc.Height||ctx.device!=d||ctx.levels.empty()){
        ctx.reset_default();try{
            for(UINT w=(desc.Width+1)/2;;w=(w+1)/2){auto* l=new Context::Level;try{ctx.levels.push_back(l);}catch(...){delete l;throw;}
                l->width=w;if(!check(d->CreateTexture(w,desc.Height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,l->texture.out(),nullptr),"summary_create_level")||
                   !check(l->texture.p->GetSurfaceLevel(0,l->surface.out()),"summary_level_surface")){ctx.reset_default();return out;}if(w==1)break;}
        }catch(...){out.hr=E_OUTOFMEMORY;out.stage="summary_level_allocate";ctx.reset_default();return out;}
        ctx.width=desc.Width;ctx.height=desc.Height;ctx.device=d;
    }
    if((!ctx.first.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(GPUSummaryFirstPS),ctx.first.out()),"summary_first_ps"))||
       (!ctx.merge.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(GPUSummaryMergePS),ctx.merge.out()),"summary_merge_ps")))return out;
    if(!check(d->GetViewport(&savedViewport),"summary_viewport")||!check(d->GetScissorRect(&savedScissor),"summary_scissor")||
       !check(d->GetPixelShaderConstantF(0,savedC0,1),"summary_constant")||
       (!state.p&&!check(d->CreateStateBlock(D3DSBT_ALL,state.out()),"summary_stateblock"))||!check(state.p->Capture(),"summary_capture_state"))return out;
    bool ready=true;for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"summary_detach_mrt");
    ready=ready&&check(d->SetVertexShader(nullptr),"summary_vs")&&check(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1),"summary_fvf")&&check(d->SetStreamSourceFreq(0,1),"summary_frequency")&&
        check(d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0),"summary_texcoord")&&check(d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE),"summary_textransform");
    for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DITHERENABLE})if(ready)ready=check(d->SetRenderState(s,FALSE),"summary_disable_state");
    ready=ready&&check(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"summary_cull")&&check(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID),"summary_fill")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"summary_colorwrite")&&check(d->SetRenderState(D3DRS_CLIPPLANEENABLE,0),"summary_clipplanes");
    for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})if(ready)ready=check(d->SetSamplerState(0,s,D3DTEXF_POINT),"summary_filter");
    ready=ready&&check(d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"summary_mip")&&check(d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"summary_u")&&check(d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"summary_v")&&check(d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE),"summary_srgb");
    IDirect3DTexture9* previous=source;UINT width=desc.Width;bool first=true;struct Quad{float x,y,z,w,u,v;};
    const bool wide=ready&&desc.Height<=4096&&ctx.glass.prepareShader(d)&&SUCCEEDED(d->SetTexture(1,nullptr));
    for(size_t i=0;ready&&i<ctx.levels.size();++i){
        const bool fold=wide&&!first;
        if(fold)i=(std::min)(i+3,ctx.levels.size()-1);
        auto* l=ctx.levels[i];
        const D3DVIEWPORT9 vp{0,0,l->width,desc.Height,0,1};
        bool scan=fold&&l->width==1&&splitProof&&!glassKey&&!prior&&!previousSeed;
        if(scan){
            scan=SUCCEEDED(d->SetSamplerState(1,D3DSAMP_MINFILTER,D3DTEXF_POINT))&&
                 SUCCEEDED(d->SetSamplerState(1,D3DSAMP_MAGFILTER,D3DTEXF_POINT))&&
                 SUCCEEDED(d->SetSamplerState(1,D3DSAMP_MIPFILTER,D3DTEXF_NONE))&&
                 SUCCEEDED(d->SetSamplerState(1,D3DSAMP_SRGBTEXTURE,FALSE))&&
                 SUCCEEDED(d->SetTexture(1,source));
        }
        const float c[4]{float(width),float(desc.Height),float(desc.Width),scan?-2.f:fold?-1.f:0.f};
        ready=check(d->SetTexture(0,nullptr),"summary_unbind_source")&&check(d->SetRenderTarget(0,l->surface.p),"summary_target")&&check(d->SetViewport(&vp),"summary_reduction_view")&&
            check(d->SetTexture(0,previous),"summary_source")&&check(d->SetPixelShader(first?ctx.first.p:fold?ctx.glass.shader.p:ctx.merge.p),"summary_ps")&&check(d->SetPixelShaderConstantF(0,c,1),"summary_size");
        const Quad q[]={{-.5f,-.5f,0,1,0,0},{float(l->width)-.5f,-.5f,0,1,1,0},{-.5f,float(desc.Height)-.5f,0,1,0,1},{float(l->width)-.5f,float(desc.Height)-.5f,0,1,1,1}};
        if(ready)ready=check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"summary_reduce_draw");previous=l->texture.p;width=l->width;first=false;
    }
    const UINT limit=(std::min)(desc.Width,desc.Height)*bf2oe_component_extent::sanitize(maximumExtentPercent)/100;
    const bool gpuGlass=ready&&glassKey&&ctx.glass.reduce(d,previous,desc.Width,desc.Height,limit,*glassKey,glassLevel,allowPrior,!transient);
    HRESULT restore=S_OK;auto put=[&](HRESULT hr){if(FAILED(hr)&&SUCCEEDED(restore))restore=hr;};
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,nullptr));put(d->SetRenderTarget(0,targets[0].p));for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,targets[i].p));
    put(state.p->Apply());put(d->SetPixelShaderConstantF(0,savedC0,1));put(d->SetViewport(&savedViewport));put(d->SetScissorRect(&savedScissor));
    out.restored=SUCCEEDED(restore);if(!out.restored){out.hr=restore;out.stage="summary_restore_failed";return out;}if(!ready)return out;
    if(gpuGlass){
        out.glassBounds=ctx.glass.box.texture.p;out.view.width=desc.Width;out.view.height=desc.Height;
        out.stage="glass_current_gpu_bounds";out.hr=S_OK;return out;
    }
    if(warmup)return out;
    if(!ctx.system.p&&!check(d->CreateOffscreenPlainSurface(1,desc.Height,D3DFMT_A32B32G32R32F,
        D3DPOOL_SYSTEMMEM,ctx.system.out(),nullptr),"summary_create_readback"))return out;
    out.rowReadback=true;
    LARGE_INTEGER tick{};
    QueryPerformanceCounter(&tick);out.readStart=tick.QuadPart;
    const HRESULT read=d->GetRenderTargetData(ctx.levels.back()->surface.p,ctx.system.p);
    QueryPerformanceCounter(&tick);out.readEnd=tick.QuadPart;
    if(!check(read,"summary_read_rows"))return out;
    std::vector<Row> rows;try{rows.resize(desc.Height);}catch(...){out.hr=E_OUTOFMEMORY;out.stage="summary_rows_allocate";return out;}
    D3DLOCKED_RECT locked{};if(!check(ctx.system.p->LockRect(&locked,nullptr,D3DLOCK_READONLY),"summary_lock_rows"))return out;
    for(UINT y=0;y<desc.Height;++y)std::memcpy(&rows[y],static_cast<const char*>(locked.pBits)+size_t(y)*locked.Pitch,sizeof(Row));
    if(!check(ctx.system.p->UnlockRect(),"summary_unlock_rows"))return out;
    QueryPerformanceCounter(&tick);out.copyEnd=tick.QuadPart;
    out.provenSeedEmpty=excludes_seed(rows[desc.Height/2],desc.Width);
    if(maximumExtentPercent&&seed_run_too_wide(rows[desc.Height/2],desc.Width,desc.Height,maximumExtentPercent)){
        out.provenTooWide=true;out.stage="legacy_seed_run_extent_limit";return out;
    }
    if(previousSeed&&out.provenSeedEmpty&&UINT(previousSeed->x)<desc.Width&&UINT(previousSeed->y)<desc.Height){
        const auto& row=rows[previousSeed->y];
        if(row.bad!=0||(row.count>0&&previousSeed->x>=row.left&&previousSeed->x<=row.right))
            out.provenSeedEmpty=false;
    }
    if(search&&out.provenSeedEmpty&&search->y1<=desc.Height&&search->x1<=desc.Width){
        // A summary row with gaps can only disprove coverage outside its hull.
        // Keep the CPU path for such ambiguous rows in the tracking window.
        for(UINT y=search->y0;y<search->y1;++y){
            const auto& row=rows[y];
            if(row.bad!=0||(row.count>0&&row.right>=search->x0&&row.left<search->x1)){
                out.provenSeedEmpty=false;break;
            }
        }
    }
    // The same rows must prove one complete, contiguous interior component.
    // A failed size check keeps the ordinary empty-seed result (no extra read).
    if(prior&&out.provenSeedEmpty&&!previousSeed&&!search){
        const bf2oe_region::Bounds view{0,0,desc.Width,desc.Height};
        auto current=prove(rows,desc.Width,desc.Height,nullptr,&view);
        if(current.eligible_region()&&prior->matches(current,desc.Width,desc.Height)){
            out.region=std::move(current);out.reacquired=true;out.provenSeedEmpty=false;
        }
        else out.region.reason=bf2oe_region::RejectReason::SeedEmpty;
    }else out.region=prove(rows,desc.Width,desc.Height,previousSeed,search);
    if(!out.region.eligible_region()){
        if(splitProof&&!out.provenSeedEmpty&&!prior&&!previousSeed){
            // Keep the complete extent for immediate CPU fallback on a
            // failed row proof or a device that cannot build the live rows.
            try{
                if(std::any_of(rows.begin(),rows.end(),[](const Row& row){return row.bad<0;})){
                    auto whole=prove_whole_runs(rows,desc.Width,desc.Height);
                    const auto fits=[&](const bf2oe_region::Result& r){
                        return r.eligible_region()&&(!maximumExtentPercent||
                            bf2oe_component_extent::extent_allows(r.bounds,{0,0,desc.Width,desc.Height},maximumExtentPercent));
                    };
                    if(fits(whole)){
                        out.region=std::move(whole);out.wholeRuns=true;
                    }else{
                        auto selected=rows;
                        auto split=prove_split(selected,desc.Width,desc.Height);
                        if(fits(split)){
                            out.region=std::move(split);out.splitRows=true;
                        }
                    }
                    for(auto& row:rows)if(row.bad<0)row.bad=0;
                }
            }catch(...){out.stage="split_rows_allocation_failed";return out;}
        }
        if(!out.provenSeedEmpty)out.fallbackCrop=coverage_bounds(rows,desc.Width,desc.Height,out.fallbackPixels);
        out.stage="summary_fallback_general_component";return out;
    }
    if(retainTransitionRows)ctx.transitionRows=std::move(rows);
    ctx.source.p=source;source->AddRef();ctx.bounds=out.region.bounds;ctx.eligible=true;
    out.view={&ctx,ctx.serial,source,desc.Width,desc.Height,ctx.bounds};out.eligible=true;out.hr=S_OK;out.stage=out.reacquired?"summary_current_reentry":"summary_current_component";return out;
}
// Some drivers defer shader compilation until the first draw. Exercise the
// private reduction once inside an existing scene, not on the first ADS.
// Only restoration failure is fatal; unsupported devices retain CPU selection.
inline bool warm_glass(IDirect3DDevice9* d,Context& ctx){
    coverage::Ref<IDirect3DTexture9> input;
    coverage::Ref<IDirect3DSurface9> level;
    constexpr UINT side=32;
    if(!d||FAILED(d->CreateTexture(side,side,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,
        D3DPOOL_DEFAULT,input.out(),nullptr))||FAILED(input.p->GetSurfaceLevel(0,level.out()))||
        FAILED(d->ColorFill(level.p,nullptr,0)))return true;
    const GlassKey key{};
    const Result r=evaluate(d,ctx,input.p,{0,0,side,side,0,1},false,80,nullptr,nullptr,nullptr,&key,1,false,true);
    ctx.reset_default();
    return r.restored;
}
} // namespace gpu_summary
