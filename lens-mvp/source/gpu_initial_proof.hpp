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
#include "gpu_seed_runs.hpp"
#include "gpu_initial_certificate.hpp"
#include "gpu_scaled_display.hpp"
#include "initial_proof_display_shader.hpp"
#include "initial_proof_validate_first_shader.hpp"
#include "initial_proof_validate_merge_shader.hpp"
#include "initial_proof_stats_first_shader.hpp"
#include "initial_proof_stats_merge_shader.hpp"
#include "initial_proof_pack_shader.hpp"

// Initial current component certificate: one compact read at scale0.
// Dense inward-scaled ordinary draws can use the current GPU follow rows.
// Other nonzero scales use exact axis mapping and another compact summary.
// Conservative display divisors 1/2/4; native DS stays bound.
namespace gpu_initial_proof {
struct Result {
    Outcome outcome=Outcome::NeedCPU;
    bf2oe_region::Result region;
    IDirect3DTexture9* displayTexture=nullptr; // Borrowed; white/zero alpha mask.
    UINT actualDivisor=1;
    bf2oe_region::Bounds displayFootprint{};
    bool scaleApplied=false,liveRows=false;
    IDirect3DTexture9* guardedBounds=nullptr; // Borrowed current GPU decision, possibly empty.
    bool restored=true,seedEmpty=false,transientSeedEmpty=false;
    bool usedReproofFootprint=false;
    unsigned compactReadbacks=0;
    unsigned long long readbackTicks=0,compactReadbackBytes=0,axisUploadBytes=0,axisUploadTicks=0;
    HRESULT hr=S_FALSE;
    const char* stage="initial_not_started";
};
struct Context {
    gpu_scaled_display::Context scaled;
    struct Level {
        coverage::Ref<IDirect3DTexture9> texture;
        coverage::Ref<IDirect3DSurface9> surface;
        UINT width=0,height=0;
    };
    std::vector<Level*> levels[4];
    coverage::Ref<IDirect3DPixelShader9> first[4],merge[4];
    coverage::Ref<IDirect3DStateBlock9> state;
    coverage::Ref<IDirect3DSurface9> system;
    IDirect3DDevice9* device=nullptr;
    UINT width=0,height=0,divisor=0;
    Context()=default;
    Context(const Context&)=delete;
    Context& operator=(const Context&)=delete;
    ~Context(){reset_all();}
    void reset_default(){scaled.reset_default();for(auto& group:levels){for(auto* l:group)delete l;group.clear();}state.reset();system.reset();width=height=divisor=0;}
    void reset_all(){reset_default();scaled.reset_all();for(unsigned g=0;g<4;++g){first[g].reset();merge[g].reset();}device=nullptr;}
};
inline Result evaluate(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,
        IDirect3DTexture9* raw,const gpu_seed_runs::Result& seed,UINT fullWidth,UINT fullHeight,
        const D3DVIEWPORT9& viewport,UINT divisor,int regionPercent,const bf2oe_region::Bounds* displayClip=nullptr,unsigned maximumExtentPercent=bf2oe_component_extent::DefaultPercent,
        bf2oe_region::BoundaryPolicy policy=bf2oe_region::BoundaryPolicy::AutomaticClosedRim,bool currentMovementVertical=false,
        const bf2oe_region::Bounds* reproofFootprint=nullptr,bool usedHistorySeed=false,bool allowLiveRows=false,bool gpuOnly=false) {
    Result out;out.actualDivisor=divisor;
    const int seedX=int(viewport.X+viewport.Width/2),seedY=int(viewport.Y+viewport.Height/2);
    auto check=[&](HRESULT hr,const char* stage){if(FAILED(hr)){out.hr=hr;out.stage=stage;return false;}return true;};
    auto reject=[&](const char* stage){out.hr=D3DERR_NOTAVAILABLE;out.stage=stage;};
    if(!bf2oe_region::valid_boundary_policy(policy)||!d||!source||!raw||!seed.eligible||!seed.restored||!seed.rows||!seed.bounds||!supported(fullWidth,fullHeight,divisor,regionPercent)||!viewport.Width||!viewport.Height||uint64_t(viewport.X)+viewport.Width>fullWidth||uint64_t(viewport.Y)+viewport.Height>fullHeight){out.hr=E_INVALIDARG;out.stage="initial_input";return out;}
    if(ctx.device&&ctx.device!=d)ctx.reset_all();
    for(auto& group:ctx.levels)for(auto* l:group)if(l->texture.p==source||l->texture.p==raw||l->texture.p==seed.rows||l->texture.p==seed.bounds){out.hr=E_INVALIDARG;out.stage="initial_source_alias";return out;}
    coverage::Ref<IDirect3DSurface9> input,targets[4],depth;
    coverage::Ref<IDirect3D9> api;
    D3DSURFACE_DESC desc{},native{},dd{};
    D3DCAPS9 caps{};
    D3DVIEWPORT9 savedViewport{};
    RECT savedScissor{};
    DWORD savedScissorEnabled=FALSE;
    float savedConstants[12]{};
    if(!check(source->GetSurfaceLevel(0,input.out()),"initial_input_surface")||
       !check(input.p->GetDesc(&desc),"initial_input_desc")||!check(d->GetDeviceCaps(&caps),"initial_caps"))return out;
    if(desc.Width!=fullWidth||desc.Height!=fullHeight||desc.Format!=D3DFMT_A8R8G8B8||desc.MultiSampleType!=D3DMULTISAMPLE_NONE||caps.PixelShaderVersion<D3DPS_VERSION(3,0)){
        reject("initial_source_domain");return out;
    }
    D3DSURFACE_DESC rawDesc{},rowDesc{},boxDesc{};
    if(!check(raw->GetLevelDesc(0,&rawDesc),"initial_raw_desc")||
       !check(seed.rows->GetLevelDesc(0,&rowDesc),"initial_rows_desc")||
       !check(seed.bounds->GetLevelDesc(0,&boxDesc),"initial_bounds_desc"))return out;
    if(rawDesc.Width!=fullWidth||rawDesc.Height!=fullHeight||rawDesc.Format!=D3DFMT_A8R8G8B8||rawDesc.MultiSampleType!=D3DMULTISAMPLE_NONE||
       rowDesc.Width!=1||rowDesc.Height!=fullHeight||rowDesc.Format!=D3DFMT_A32B32G32R32F||
       boxDesc.Width!=1||boxDesc.Height!=1||boxDesc.Format!=D3DFMT_A32B32G32R32F){reject("initial_source_domain");return out;}
    const UINT slots=(std::min)(4u,UINT(caps.NumSimultaneousRTs));
    if(!slots){reject("initial_no_targets");return out;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"initial_get_target"))return out;}
    HRESULT h=d->GetDepthStencilSurface(depth.out());
    if(h!=D3DERR_NOTFOUND&&!check(h,"initial_get_depth"))return out;
    if(!targets[0].p||!check(targets[0].p->GetDesc(&native),"initial_native_desc"))return out;
    if(native.Width!=fullWidth||native.Height!=fullHeight||native.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("initial_native_domain");return out;}
    // Keep the actual native DS attached, including during reduction draws.
    if(depth.p){
        if(!check(depth.p->GetDesc(&dd),"initial_depth_desc"))return out;
        if(dd.Width<fullWidth||dd.Height<fullHeight||dd.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("initial_depth_domain");return out;}
    }
    D3DDEVICE_CREATION_PARAMETERS creation{};
    D3DDISPLAYMODE display{};
    if(!check(d->GetDirect3D(api.out()),"initial_api")||!check(d->GetCreationParameters(&creation),"initial_creation")||
       !check(api.p->GetAdapterDisplayMode(creation.AdapterOrdinal,&display),"initial_display"))return out;
    if(!check(api.p->CheckDeviceFormat(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DUSAGE_RENDERTARGET,D3DRTYPE_TEXTURE,D3DFMT_A32B32G32R32F),"initial_float_support"))return out;
    if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A32B32G32R32F,dd.Format),"initial_depth_match"))return out;
    if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A8R8G8B8,dd.Format),"initial_display_depth_match"))return out;
    // Full-resolution row proofs already include a live center and area.
    // The separate reduced display texture is consumed only by unscaled
    // callers that cannot draw rows. Scaled masks have their own verification.
    const bool directRows=allowLiveRows&&regionPercent==0;
    const bool needDisplay=!gpuOnly&&!directRows&&regionPercent==0;
    if(ctx.width!=fullWidth||ctx.height!=fullHeight||ctx.divisor!=divisor||
       ctx.levels[1].empty()||(needDisplay&&ctx.levels[0].empty())){
        ctx.reset_default();ctx.device=d;
        try{
            for(unsigned group=needDisplay?0u:1u;group<4;++group){
                UINT w=group==0?(fullWidth+divisor-1)/divisor:group==1?fullWidth:group==2?2:3;
                UINT hgt=group==0?(fullHeight+divisor-1)/divisor:group==3?1:fullHeight;
                do {
                    if(group==1){w=(w+3)/4;hgt=(hgt+3)/4;}
                    if(group==2)hgt=(hgt+15)/16;
                    auto* l=new Context::Level;
                    try{ctx.levels[group].push_back(l);}catch(...){delete l;throw;}
                    l->width=w;l->height=hgt;
                    const auto format=group==0?D3DFMT_A8R8G8B8:D3DFMT_A32B32G32R32F;
                    if(!check(d->CreateTexture(w,hgt,1,D3DUSAGE_RENDERTARGET,format,D3DPOOL_DEFAULT,l->texture.out(),nullptr),"initial_create_level")||
                       !check(l->texture.p->GetSurfaceLevel(0,l->surface.out()),"initial_level_surface")){ctx.reset_default();return out;}
                }while((group==1&&(w>1||hgt>1))||(group==2&&hgt>1));
            }
        }catch(...){out.hr=E_OUTOFMEMORY;out.stage="initial_allocate";ctx.reset_default();return out;}
        ctx.width=fullWidth;ctx.height=fullHeight;ctx.divisor=divisor;
    }
    if(!ctx.system.p&&!check(d->CreateOffscreenPlainSurface(3,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,ctx.system.out(),nullptr),"initial_create_system"))return out;
    const BYTE* firstCode[4]{InitialProofDisplayPS,InitialProofValidateFirstPS,InitialProofStatsFirstPS,InitialProofPackPS};
    const BYTE* mergeCode[4]{nullptr,InitialProofValidateMergePS,InitialProofStatsMergePS,nullptr};
    for(unsigned g=needDisplay?0u:1u;g<4;++g){
        if((!ctx.first[g].p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(firstCode[g]),ctx.first[g].out()),"initial_first_ps"))||
           (mergeCode[g]&&!ctx.merge[g].p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(mergeCode[g]),ctx.merge[g].out()),"initial_merge_ps")))return out;
    }
    if(!ctx.state.p&&!check(d->CreateStateBlock(D3DSBT_ALL,ctx.state.out()),"initial_create_state"))return out;
    if(!check(d->GetViewport(&savedViewport),"initial_viewport")||!check(d->GetScissorRect(&savedScissor),"initial_scissor")||
       !check(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&savedScissorEnabled),"initial_scissor_enabled")||
       !check(d->GetPixelShaderConstantF(0,savedConstants,3),"initial_constant")||!check(ctx.state.p->Capture(),"initial_capture"))return out;
    bool ready=true;
    // A previously consumed bounds texture may still occupy any pixel sampler.
    for(UINT i=0;i<16&&ready;++i)ready=check(d->SetTexture(i,nullptr),"initial_unbind_sampler");
    for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"initial_detach_mrt");
    ready=ready&&check(d->SetVertexShader(nullptr),"initial_vs")&&check(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1),"initial_fvf")&&
        check(d->SetStreamSourceFreq(0,1),"initial_frequency")&&check(d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0),"initial_texcoord")&&
        check(d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE),"initial_transform");
    for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DITHERENABLE})
        if(ready)ready=check(d->SetRenderState(s,FALSE),"initial_disable_state");
    ready=ready&&check(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"initial_cull")&&check(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID),"initial_fill")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"initial_colorwrite")&&check(d->SetRenderState(D3DRS_CLIPPLANEENABLE,0),"initial_clipplanes")&&
        check(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu),"initial_multisample_mask");
    for(UINT sampler=0;sampler<5&&ready;++sampler){
        for(auto state:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})if(ready)ready=check(d->SetSamplerState(sampler,state,D3DTEXF_POINT),"initial_filter");
        ready=ready&&check(d->SetSamplerState(sampler,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"initial_mip")&&check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"initial_u")&&
            check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"initial_v")&&check(d->SetSamplerState(sampler,D3DSAMP_SRGBTEXTURE,FALSE),"initial_srgb");
    }
    struct Quad{float x,y,z,w,u,v;};
    const UINT displayWidth=(fullWidth+divisor-1)/divisor,displayHeight=(fullHeight+divisor-1)/divisor;
    for(unsigned group=needDisplay?0u:1u;group<4&&ready;++group){
        UINT sw=fullWidth,sh=fullHeight;bool first=true;IDirect3DTexture9* previous=nullptr;
        for(auto* l:ctx.levels[group]){
            if(!ready)break;
            IDirect3DTexture9* textures[5]{};
            if(!first)textures[0]=previous;
            else if(group==0){textures[0]=seed.rows;textures[1]=seed.bounds;}
            else if(group==1){textures[0]=source;textures[1]=raw;textures[2]=seed.rows;textures[3]=seed.bounds;textures[4]=needDisplay?ctx.levels[0].back()->texture.p:source;}
            else if(group==2){textures[0]=seed.rows;textures[1]=seed.bounds;}
            else {textures[0]=seed.bounds;textures[1]=ctx.levels[2].back()->texture.p;textures[2]=ctx.levels[1].back()->texture.p;}
            for(UINT i=0;i<5&&ready;++i)ready=check(d->SetTexture(i,nullptr),"initial_unbind_input");
            const D3DVIEWPORT9 vp{0,0,l->width,l->height,0,1};
            const float c[12]{float(sw),float(sh),needDisplay?float(displayWidth):-1.f,float(displayHeight),
                float(viewport.X),float(viewport.Y),float(viewport.X+viewport.Width),float(viewport.Y+viewport.Height),float(seedX),float(seedY),
                policy==bf2oe_region::BoundaryPolicy::MarkedVisibleComponent?1.f:0.f,group==3&&gpuOnly?2.f:usedHistorySeed&&reproofFootprint?1.f:0.f};
            ready=ready&&check(d->SetRenderTarget(0,l->surface.p),"initial_target")&&check(d->SetViewport(&vp),"initial_viewport");
            for(UINT i=0;i<5&&ready;++i)ready=check(d->SetTexture(i,textures[i]),"initial_input");
            ready=ready&&check(d->SetPixelShader(first?ctx.first[group].p:ctx.merge[group].p),"initial_ps")&&check(d->SetPixelShaderConstantF(0,c,3),"initial_constants");
            const Quad q[]={{-.5f,-.5f,0,1,0,0},{float(l->width)-.5f,-.5f,0,1,1,0},{-.5f,float(l->height)-.5f,0,1,0,1},{float(l->width)-.5f,float(l->height)-.5f,0,1,1,1}};
            if(ready)ready=check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"initial_draw");
            previous=l->texture.p;sw=l->width;sh=l->height;first=false;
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
    if(!out.restored){out.outcome=Outcome::FatalRestore;out.hr=restoration;out.stage="initial_restore_failed";return out;}
    if(!ready)return out;
    if(gpuOnly){
        out.guardedBounds=ctx.levels[3].back()->texture.p;
        out.hr=S_OK;out.stage="seed_cooldown_gpu_bounds";
        return out;
    }
    LARGE_INTEGER began{},ended{};const bool clock=QueryPerformanceCounter(&began)!=0;
    float values[12]{};
    ++out.compactReadbacks;out.compactReadbackBytes+=48;
    const auto read=[&]()->HRESULT{
        HRESULT h=d->GetRenderTargetData(ctx.levels[3].back()->surface.p,ctx.system.p);
        if(FAILED(h)){out.stage="initial_certificate_readback";return h;}
        D3DLOCKED_RECT lock{};h=ctx.system.p->LockRect(&lock,nullptr,D3DLOCK_READONLY);
        if(FAILED(h)){out.stage="initial_certificate_lock";return h;}
        const bool valid=lock.pBits&&lock.Pitch>=int(sizeof(values));
        if(valid)std::memcpy(values,lock.pBits,sizeof(values));
        h=ctx.system.p->UnlockRect();
        if(FAILED(h)){out.stage="initial_certificate_unlock";ctx.system.reset();return h;}
        if(!valid){out.stage="initial_certificate_layout";return E_FAIL;}
        return S_OK;
    }();
    if(clock&&QueryPerformanceCounter(&ended)&&ended.QuadPart>=began.QuadPart)out.readbackTicks=static_cast<unsigned long long>(ended.QuadPart-began.QuadPart);
    out.hr=read;if(FAILED(read))return out;
    auto certificate=decode(values,fullWidth,fullHeight,{viewport.X,viewport.Y,viewport.X+viewport.Width,viewport.Y+viewport.Height},
        needDisplay,maximumExtentPercent,policy,currentMovementVertical,reproofFootprint);
    out.outcome=certificate.outcome;out.region=std::move(certificate.region);out.seedEmpty=certificate.seedEmpty;out.transientSeedEmpty=certificate.transientSeedEmpty;out.stage=certificate.stage;
    out.usedReproofFootprint=certificate.usedReproofFootprint;
    if(out.outcome==Outcome::Accepted){
        out.displayFootprint=out.region.bounds;
        if(directRows||(allowLiveRows&&displayClip&&live_rows_nonempty(out.region,*displayClip,regionPercent))){
            // Same exact current rows and shader used by the next follow draw.
            // No scaled axis upload or second proof transfer.
            out.liveRows=true;out.actualDivisor=1;out.stage="initial_current_gpu_rows";
        }else if(!regionPercent)out.displayTexture=ctx.levels[0].back()->texture.p;
        else {
            const bf2oe_region::Bounds defaultClip{viewport.X,viewport.Y,viewport.X+viewport.Width,viewport.Y+viewport.Height};
            const auto scaled=gpu_scaled_display::evaluate(d,ctx.scaled,seed.rows,seed.bounds,fullWidth,fullHeight,out.region.bounds,displayClip?*displayClip:defaultClip,divisor,regionPercent);
            out.compactReadbacks+=scaled.compactReadbacks;out.compactReadbackBytes+=32ull*scaled.compactReadbacks;out.readbackTicks+=scaled.readbackTicks;
            out.axisUploadBytes=scaled.axisUploadBytes;out.axisUploadTicks=scaled.axisUploadTicks;
            out.outcome=scaled.outcome;out.restored=scaled.restored;out.hr=scaled.hr;out.stage=scaled.stage;
            if(scaled.outcome==Outcome::Accepted){out.displayTexture=scaled.displayTexture;out.displayFootprint=scaled.footprint;out.actualDivisor=scaled.actualDivisor;out.scaleApplied=true;}
        }
    }
    return out;
}
} // namespace gpu_initial_proof
