#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <cstdint>
#include <vector>
#include "coverage.hpp"
#include <cstring>
#include <array>
#include "gpu_initial_certificate.hpp"
#include "scale_axis_map.hpp"
#include "initial_scale_mask_shader.hpp"
#include "initial_scale_display_shader.hpp"
#include "initial_scale_summary_first_shader.hpp"
#include "initial_scale_summary_merge_shader.hpp"

// Exact nonzero display scaling from a CPU double axis map.
// One additional compact read; no full-mask CPU transfer. Native DS stays bound.
namespace gpu_scaled_display {
using gpu_initial_proof::Outcome;
struct Result {
    Outcome outcome=Outcome::NeedCPU;
    IDirect3DTexture9* displayTexture=nullptr;
    bf2oe_region::Bounds footprint{};
    UINT actualDivisor=1;
    bool restored=true;
    unsigned compactReadbacks=0;
    unsigned long long readbackTicks=0,axisUploadTicks=0,axisUploadBytes=0;
    HRESULT hr=S_FALSE;
    const char* stage="scaled_not_started";
};
struct Context {
    struct Level {
        coverage::Ref<IDirect3DTexture9> texture;
        coverage::Ref<IDirect3DSurface9> surface;
        UINT width=0,height=0;
    };
    std::vector<Level*> levels[3];
    coverage::Ref<IDirect3DPixelShader9> first[3],merge[3];
    coverage::Ref<IDirect3DStateBlock9> state;
    coverage::Ref<IDirect3DSurface9> system,axisSurface,axisUpload;
    coverage::Ref<IDirect3DTexture9> axis;
    std::array<std::int64_t,11> axisKey{};
    bool axisReady=false;
    IDirect3DDevice9* device=nullptr;
    UINT width=0,height=0,divisor=0;
    Context()=default;
    Context(const Context&)=delete;
    Context& operator=(const Context&)=delete;
    ~Context(){reset_all();}
    void reset_default(){for(auto& group:levels){for(auto* l:group)delete l;group.clear();}state.reset();system.reset();axis.reset();axisSurface.reset();axisUpload.reset();axisReady=false;width=height=divisor=0;}
    void reset_all(){reset_default();for(unsigned g=0;g<3;++g){first[g].reset();merge[g].reset();}device=nullptr;}
};
inline Result evaluate(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,
        IDirect3DTexture9* bounds,UINT fullWidth,UINT fullHeight,
        const bf2oe_region::Bounds& original,const bf2oe_region::Bounds& clip,UINT divisor,int regionPercent) {
    Result out;out.actualDivisor=divisor;
    auto check=[&](HRESULT hr,const char* stage){if(FAILED(hr)){out.hr=hr;out.stage=stage;return false;}return true;};
    auto reject=[&](const char* stage){out.hr=D3DERR_NOTAVAILABLE;out.stage=stage;};
    if(!d||!source||!bounds||!gpu_initial_proof::supported(fullWidth,fullHeight,divisor,regionPercent)||!regionPercent||
       clip.x0>=clip.x1||clip.y0>=clip.y1||clip.x1>fullWidth||clip.y1>fullHeight){out.hr=E_INVALIDARG;out.stage="scaled_input";return out;}
    if(ctx.device&&ctx.device!=d)ctx.reset_all();
    for(auto& group:ctx.levels)for(auto* l:group)if(l->texture.p==source||l->texture.p==bounds){out.hr=E_INVALIDARG;out.stage="scaled_source_alias";return out;}
    coverage::Ref<IDirect3DSurface9> input,targets[4],depth;
    coverage::Ref<IDirect3D9> api;
    D3DSURFACE_DESC desc{},native{},dd{};
    D3DCAPS9 caps{};
    D3DVIEWPORT9 savedViewport{};
    RECT savedScissor{};
    DWORD savedScissorEnabled=FALSE;
    float savedConstants[12]{};
    if(!check(source->GetSurfaceLevel(0,input.out()),"scaled_input_surface")||
       !check(input.p->GetDesc(&desc),"scaled_input_desc")||!check(d->GetDeviceCaps(&caps),"scaled_caps"))return out;
    if(desc.Width!=1||desc.Height!=fullHeight||desc.Format!=D3DFMT_A32B32G32R32F||desc.MultiSampleType!=D3DMULTISAMPLE_NONE||caps.PixelShaderVersion<D3DPS_VERSION(3,0)){
        reject("scaled_source_domain");return out;
    }
    D3DSURFACE_DESC boxDesc{};
    if(!check(bounds->GetLevelDesc(0,&boxDesc),"scaled_bounds_desc"))return out;
    if(boxDesc.Width!=1||boxDesc.Height!=1||boxDesc.Format!=D3DFMT_A32B32G32R32F){reject("scaled_source_domain");return out;}
    const UINT slots=(std::min)(4u,UINT(caps.NumSimultaneousRTs));
    if(!slots){reject("scaled_no_targets");return out;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"scaled_get_target"))return out;}
    HRESULT h=d->GetDepthStencilSurface(depth.out());
    if(h!=D3DERR_NOTFOUND&&!check(h,"scaled_get_depth"))return out;
    if(!targets[0].p||!check(targets[0].p->GetDesc(&native),"scaled_native_desc"))return out;
    if(native.Width!=fullWidth||native.Height!=fullHeight||native.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("scaled_native_domain");return out;}
    // Keep the actual native DS attached, including during reduction draws.
    if(depth.p){
        if(!check(depth.p->GetDesc(&dd),"scaled_depth_desc"))return out;
        if(dd.Width<fullWidth||dd.Height<fullHeight||dd.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("scaled_depth_domain");return out;}
    }
    D3DDEVICE_CREATION_PARAMETERS creation{};
    D3DDISPLAYMODE displayMode{};
    if(!check(d->GetDirect3D(api.out()),"scaled_api")||!check(d->GetCreationParameters(&creation),"scaled_creation")||
       !check(api.p->GetAdapterDisplayMode(creation.AdapterOrdinal,&displayMode),"scaled_display"))return out;
    if(!check(api.p->CheckDeviceFormat(creation.AdapterOrdinal,creation.DeviceType,displayMode.Format,D3DUSAGE_RENDERTARGET,D3DRTYPE_TEXTURE,D3DFMT_A32B32G32R32F),"scaled_float_support"))return out;
    if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,displayMode.Format,D3DFMT_A32B32G32R32F,dd.Format),"scaled_depth_match"))return out;
    if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,displayMode.Format,D3DFMT_A8R8G8B8,dd.Format),"scaled_display_depth_match"))return out;
    if(ctx.width!=fullWidth||ctx.height!=fullHeight||ctx.divisor!=divisor||ctx.levels[0].empty()){
        ctx.reset_default();ctx.device=d;
        try{
            for(unsigned group=0;group<3;++group){
                if(group==1&&divisor==1)continue;
                UINT w=group==1?(fullWidth+divisor-1)/divisor:fullWidth;
                UINT hgt=group==1?(fullHeight+divisor-1)/divisor:fullHeight;
                do {
                    if(group==2){w=(w+3)/4;hgt=(hgt+3)/4;}
                    auto* l=new Context::Level;
                    try{ctx.levels[group].push_back(l);}catch(...){delete l;throw;}
                    l->width=group==2?2*w:w;l->height=hgt;
                    const auto format=group<2?D3DFMT_A8R8G8B8:D3DFMT_A32B32G32R32F;
                    if(!check(d->CreateTexture(l->width,hgt,1,D3DUSAGE_RENDERTARGET,format,D3DPOOL_DEFAULT,l->texture.out(),nullptr),"scaled_create_level")||
                       !check(l->texture.p->GetSurfaceLevel(0,l->surface.out()),"scaled_level_surface")){ctx.reset_default();return out;}
                }while(group==2&&(w>1||hgt>1));
            }
        }catch(...){out.hr=E_OUTOFMEMORY;out.stage="scaled_allocate";ctx.reset_default();return out;}
        ctx.width=fullWidth;ctx.height=fullHeight;ctx.divisor=divisor;
    }
    const UINT axisWidth=(std::max)(fullWidth,fullHeight);
    if(!ctx.system.p&&!check(d->CreateOffscreenPlainSurface(2,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,ctx.system.out(),nullptr),"scaled_create_system"))return out;
    if(!ctx.axis.p){
        if(!check(d->CreateTexture(axisWidth,2,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,ctx.axis.out(),nullptr),"scaled_axis_texture")||
           !check(ctx.axis.p->GetSurfaceLevel(0,ctx.axisSurface.out()),"scaled_axis_surface")){ctx.axis.reset();ctx.axisSurface.reset();return out;}
    }
    if(!ctx.axisUpload.p&&!check(d->CreateOffscreenPlainSurface(axisWidth,2,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,ctx.axisUpload.out(),nullptr),"scaled_axis_upload"))return out;
    const std::array<std::int64_t,11> key{{fullWidth,fullHeight,regionPercent,original.x0,original.y0,original.x1,original.y1,clip.x0,clip.y0,clip.x1,clip.y1}};
    if(!ctx.axisReady||ctx.axisKey!=key){
        ctx.axisReady=false;bf2oe_scale_axis::Map map;
        if(!map.prepare(fullWidth,fullHeight,original,regionPercent,clip)){out.hr=E_INVALIDARG;out.stage="scaled_axis_prepare";return out;}
        LARGE_INTEGER started{},finished{};const bool timed=QueryPerformanceCounter(&started)!=0;
        D3DLOCKED_RECT lock{};HRESULT h=ctx.axisUpload.p->LockRect(&lock,nullptr,0);
        if(FAILED(h)){out.hr=h;out.stage="scaled_axis_lock";return out;}
        const bool layout=lock.pBits&&lock.Pitch>=int(axisWidth*16);
        if(layout)for(UINT y=0;y<2;++y){auto* row=reinterpret_cast<float*>(static_cast<unsigned char*>(lock.pBits)+size_t(y)*lock.Pitch);
            const auto& values=y?map.y:map.x;
            for(UINT x=0;x<axisWidth;++x){row[4*x]=x<values.size()?float(values[x]):-1.f;row[4*x+1]=row[4*x+2]=row[4*x+3]=0;}}
        h=ctx.axisUpload.p->UnlockRect();
        if(FAILED(h)){ctx.axisUpload.reset();out.hr=h;out.stage="scaled_axis_unlock";return out;}
        if(!layout){out.hr=E_FAIL;out.stage="scaled_axis_layout";return out;}
        h=d->UpdateSurface(ctx.axisUpload.p,nullptr,ctx.axisSurface.p,nullptr);
        if(timed&&QueryPerformanceCounter(&finished)&&finished.QuadPart>=started.QuadPart)out.axisUploadTicks=static_cast<unsigned long long>(finished.QuadPart-started.QuadPart);
        if(FAILED(h)){out.hr=h;out.stage="scaled_axis_transfer";return out;}
        out.axisUploadBytes=static_cast<unsigned long long>(axisWidth)*32;ctx.axisKey=key;ctx.axisReady=true;
    }
    const BYTE* firstCode[3]{InitialScaleMaskPS,InitialScaleDisplayPS,InitialScaleSummaryFirstPS};
    for(unsigned g=0;g<3;++g)if(!ctx.first[g].p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(firstCode[g]),ctx.first[g].out()),"scaled_first_ps"))return out;
    if(!ctx.merge[2].p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(InitialScaleSummaryMergePS),ctx.merge[2].out()),"scaled_merge_ps"))return out;
    if(!ctx.state.p&&!check(d->CreateStateBlock(D3DSBT_ALL,ctx.state.out()),"scaled_create_state"))return out;
    if(!check(d->GetViewport(&savedViewport),"scaled_viewport")||!check(d->GetScissorRect(&savedScissor),"scaled_scissor")||
       !check(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&savedScissorEnabled),"scaled_scissor_enabled")||
       !check(d->GetPixelShaderConstantF(0,savedConstants,3),"scaled_constant")||!check(ctx.state.p->Capture(),"scaled_capture"))return out;
    bool ready=true;
    // A previously consumed bounds texture may still occupy any pixel sampler.
    for(UINT i=0;i<16&&ready;++i)ready=check(d->SetTexture(i,nullptr),"scaled_unbind_sampler");
    for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"scaled_detach_mrt");
    ready=ready&&check(d->SetVertexShader(nullptr),"scaled_vs")&&check(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1),"scaled_fvf")&&
        check(d->SetStreamSourceFreq(0,1),"scaled_frequency")&&check(d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0),"scaled_texcoord")&&
        check(d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE),"scaled_transform");
    for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DITHERENABLE})
        if(ready)ready=check(d->SetRenderState(s,FALSE),"scaled_disable_state");
    ready=ready&&check(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"scaled_cull")&&check(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID),"scaled_fill")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"scaled_colorwrite")&&check(d->SetRenderState(D3DRS_CLIPPLANEENABLE,0),"scaled_clipplanes")&&
        check(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu),"scaled_multisample_mask");
    for(UINT sampler=0;sampler<5&&ready;++sampler){
        for(auto state:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})if(ready)ready=check(d->SetSamplerState(sampler,state,D3DTEXF_POINT),"scaled_filter");
        ready=ready&&check(d->SetSamplerState(sampler,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"scaled_mip")&&check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"scaled_u")&&
            check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"scaled_v")&&check(d->SetSamplerState(sampler,D3DSAMP_SRGBTEXTURE,FALSE),"scaled_srgb");
    }
    struct Quad{float x,y,z,w,u,v;};
    const UINT displayWidth=(fullWidth+divisor-1)/divisor,displayHeight=(fullHeight+divisor-1)/divisor;
    IDirect3DTexture9* display=divisor==1?ctx.levels[0].back()->texture.p:ctx.levels[1].back()->texture.p;
    for(unsigned group=0;group<3&&ready;++group){
        if(ctx.levels[group].empty())continue;
        UINT sw=fullWidth,sh=fullHeight;bool first=true;IDirect3DTexture9* previous=nullptr;
        for(auto* l:ctx.levels[group]){
            if(!ready)break;
            IDirect3DTexture9* textures[3]{};
            if(!first)textures[0]=previous;
            else if(group==0){textures[0]=source;textures[1]=bounds;textures[2]=ctx.axis.p;}
            else if(group==1)textures[0]=ctx.levels[0].back()->texture.p;
            else {textures[0]=ctx.levels[0].back()->texture.p;textures[1]=display;}
            for(UINT i=0;i<3&&ready;++i)ready=check(d->SetTexture(i,nullptr),"scaled_unbind_input");
            const D3DVIEWPORT9 vp{0,0,l->width,l->height,0,1};
            const float c[12]{float(sw),float(sh),float(fullWidth),float(fullHeight),float(displayWidth),float(displayHeight),float(axisWidth),0,0,0,0,0};
            ready=ready&&check(d->SetRenderTarget(0,l->surface.p),"scaled_target")&&check(d->SetViewport(&vp),"scaled_viewport");
            for(UINT i=0;i<3&&ready;++i)ready=check(d->SetTexture(i,textures[i]),"scaled_input");
            ready=ready&&check(d->SetPixelShader(first?ctx.first[group].p:ctx.merge[group].p),"scaled_ps")&&check(d->SetPixelShaderConstantF(0,c,3),"scaled_constants");
            const Quad q[]={{-.5f,-.5f,0,1,0,0},{float(l->width)-.5f,-.5f,0,1,1,0},{-.5f,float(l->height)-.5f,0,1,0,1},{float(l->width)-.5f,float(l->height)-.5f,0,1,1,1}};
            if(ready)ready=check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"scaled_draw");
            previous=l->texture.p;sw=group==2?l->width/2:l->width;sh=l->height;first=false;
        }
    }
    HRESULT restoration=S_OK;
    auto put=[&](HRESULT hr){if(FAILED(hr)&&SUCCEEDED(restoration))restoration=hr;};
    for(UINT i=0;i<5;++i)put(d->SetTexture(i,nullptr));
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,nullptr));
    put(d->SetRenderTarget(0,targets[0].p));
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,targets[i].p));
    put(ctx.state.p->Apply());put(d->SetPixelShaderConstantF(0,savedConstants,3));put(d->SetViewport(&savedViewport));
    put(d->SetScissorRect(&savedScissor));put(d->SetRenderState(D3DRS_SCISSORTESTENABLE,savedScissorEnabled));
    out.restored=SUCCEEDED(restoration);
    if(!out.restored){out.outcome=Outcome::FatalRestore;out.hr=restoration;out.stage="scaled_restore_failed";return out;}
    if(!ready)return out;
    LARGE_INTEGER began{},ended{};const bool clock=QueryPerformanceCounter(&began)!=0;
    float values[8]{};
    ++out.compactReadbacks;
    const auto read=[&]()->HRESULT{
        HRESULT h=d->GetRenderTargetData(ctx.levels[2].back()->surface.p,ctx.system.p);
        if(FAILED(h)){out.stage="scaled_certificate_readback";return h;}
        D3DLOCKED_RECT lock{};h=ctx.system.p->LockRect(&lock,nullptr,D3DLOCK_READONLY);
        if(FAILED(h)){out.stage="scaled_certificate_lock";return h;}
        const bool valid=lock.pBits&&lock.Pitch>=int(sizeof(values));
        if(valid)std::memcpy(values,lock.pBits,sizeof(values));
        h=ctx.system.p->UnlockRect();
        if(FAILED(h)){out.stage="scaled_certificate_unlock";ctx.system.reset();return h;}
        if(!valid){out.stage="scaled_certificate_layout";return E_FAIL;}
        return S_OK;
    }();
    if(clock&&QueryPerformanceCounter(&ended)&&ended.QuadPart>=began.QuadPart)out.readbackTicks=static_cast<unsigned long long>(ended.QuadPart-began.QuadPart);
    out.hr=read;if(FAILED(read))return out;
    std::uint32_t v[8]{};
    for(unsigned i=0;i<8;++i){if(!std::isfinite(values[i])||values[i]<0||values[i]>4194304.f||std::floor(values[i])!=values[i]){out.stage="scaled_certificate_invalid";return out;}v[i]=static_cast<std::uint32_t>(values[i]);}
    if(!v[4]){
        if(v[0]!=fullWidth||v[1]!=fullHeight||v[2]||v[3]||v[5]||v[6]||v[7]){out.stage="scaled_certificate_invalid";return out;}
        out.outcome=Outcome::DefiniteReject;out.stage="scaled_mask_empty";return out;
    }
    if(v[0]>=v[2]||v[1]>=v[3]||v[2]>clip.x1||v[3]>clip.y1||v[0]<clip.x0||v[1]<clip.y0||v[4]>std::uint64_t(v[2]-v[0])*(v[3]-v[1])||v[5]>1||v[6]||v[7]){out.stage="scaled_certificate_invalid";return out;}
    out.footprint={v[0],v[1],v[2],v[3]};out.actualDivisor=v[5]?divisor:1;
    out.displayTexture=v[5]?display:ctx.levels[0].back()->texture.p;
    out.outcome=Outcome::Accepted;out.stage=v[5]?"scaled_gpu_exact":"scaled_reduced_empty_full_gpu";
    return out;
}
} // namespace gpu_scaled_display
