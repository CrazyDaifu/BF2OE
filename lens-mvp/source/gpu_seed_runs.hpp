#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include "coverage.hpp"
#include "seed_runs_nearest_first_shader.hpp"
#include "seed_runs_nearest_merge_shader.hpp"
#include "seed_runs_run_first_shader.hpp"
#include "seed_runs_run_merge_shader.hpp"
#include "seed_runs_chain_first_shader.hpp"
#include "seed_runs_chain_merge_shader.hpp"
#include "seed_runs_bounds_first_shader.hpp"
#include "seed_runs_bounds_merge_shader.hpp"
#include "seed_recovery_rows_shader.hpp"
#include "seed_recovery_bounds_shader.hpp"
#include "seed_recovery_domain.hpp"

// Current visible seed-connected row-run subset; initial CPU equality admission
// is mandatory. Steady frames do not repeat the original raw-occlusion-rim proof.
// No readback, no CPU mask construction, and no depth-stencil binding changes.
namespace gpu_seed_runs {
struct Result {
    IDirect3DTexture9* rows=nullptr; // Borrowed 1 x H: left/rightExclusive/valid/bad.
    IDirect3DTexture9* bounds=nullptr; // Borrowed 1 x 1: minXY/maxExclusiveXY.
    bool eligible=false,restored=true;
    HRESULT hr=S_FALSE;
    const char* stage="seed_runs_not_started";
    IDirect3DTexture9* recoveryBounds=nullptr; // Current-only; empty when ordinary rows pass.
};
struct Context {
    struct Level {
        coverage::Ref<IDirect3DTexture9> texture;
        coverage::Ref<IDirect3DSurface9> surface;
        UINT width=0,height=0;
    };
    std::vector<Level*> levels[4];
    coverage::Ref<IDirect3DPixelShader9> first[4],merge[4];
    coverage::Ref<IDirect3DStateBlock9> state;
    coverage::Ref<IDirect3DTexture9> lastVisible[2];
    coverage::Ref<IDirect3DSurface9> lastVisibleSurface[2];
    Level recovery[2];
    coverage::Ref<IDirect3DPixelShader9> recoveryShaders[2];
    unsigned committedSlot=0,pendingSlot=0;
    bool pending=false;
    IDirect3DDevice9* device=nullptr;
    UINT width=0,height=0;
    // Identity of the successful composite whose last visible footprint can seed the next draw.
    std::array<uint32_t,37> committedKey{};
    // Each of the two existing GPU bounds textures may retain a distinct
    // proven sort range during rapid alternation. Never alias by geometry.
    struct SortHint {std::array<uint32_t,37> key{};uint64_t frame=0;};
    std::array<SortHint,2> sortHints{};
    bool restore_sort(const std::array<uint32_t,37>& key,uint64_t frame){
        if(committedKey==key)return true;
        for(unsigned i=0;i<sortHints.size();++i){
            const auto& h=sortHints[i];
            if(h.key==key&&key[0]&&frame>h.frame&&frame-h.frame<=3&&lastVisible[i].p){
                committedKey=key;committedSlot=i;return true;
            }
        }
        return false;
    }
    Context()=default;
    Context(const Context&)=delete;
    Context& operator=(const Context&)=delete;
    ~Context(){reset_all();}
    void commit(const std::array<uint32_t,37>& key){
        if(pending){committedKey=key;committedSlot=pendingSlot;pending=false;}
    }
    void reset_default(){sortHints={};committedKey={};pending=false;committedSlot=pendingSlot=0;
        for(auto& target:recovery){target.surface.reset();target.texture.reset();}
        for(unsigned i=0;i<2;++i){lastVisibleSurface[i].reset();lastVisible[i].reset();}for(auto& group:levels){for(auto* l:group)delete l;group.clear();}state.reset();width=height=0;}
    void reset_all(){reset_default();for(unsigned g=0;g<4;++g){first[g].reset();merge[g].reset();}for(auto& shader:recoveryShaders)shader.reset();device=nullptr;}
};
// Runs inside the ordinary reduction's state transaction. The two shaders
// leave the normal rows and bounds intact and do no scan for a valid base box.
inline bool recover_bounds(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,
        const D3DVIEWPORT9& viewport,UINT limit) {
    const BYTE* code[]{SeedRecoveryRowsPS,SeedRecoveryBoundsPS};
    for(unsigned i=0;i<2;++i){
        auto& level=ctx.recovery[i];
        if(!level.surface.p&&
           (FAILED(d->CreateTexture(1,i?1u:ctx.height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,
                                    D3DPOOL_DEFAULT,level.texture.out(),nullptr))||
            FAILED(level.texture.p->GetSurfaceLevel(0,level.surface.out()))))return false;
        if(!ctx.recoveryShaders[i].p&&FAILED(d->CreatePixelShader(
            reinterpret_cast<const DWORD*>(code[i]),ctx.recoveryShaders[i].out())))return false;
    }
    const float constants[]{float(viewport.X),float(viewport.Y),float(viewport.X+viewport.Width),float(viewport.Y+viewport.Height),
                            float(ctx.width),float(ctx.height),float(limit),float(bf2oe_seed_recovery::HalfSpan)};
    if(FAILED(d->SetTexture(0,nullptr))||FAILED(d->SetTexture(1,nullptr))||FAILED(d->SetTexture(2,nullptr))||
       FAILED(d->SetRenderTarget(0,ctx.recovery[0].surface.p))||
       FAILED(d->SetTexture(1,ctx.levels[3].back()->texture.p))||
       FAILED(d->SetTexture(2,ctx.lastVisible[ctx.committedSlot].p))||
       FAILED(d->SetPixelShaderConstantF(0,constants,2)))return false;
    struct Quad {float x,y,z,w,u,v;};
    for(unsigned i=0;i<2;++i){
        const UINT height=i?1u:ctx.height;
        const D3DVIEWPORT9 view{0,0,1,height,0,1};
        const Quad quad[]{{-.5f,-.5f,0,1,0,0},{.5f,-.5f,0,1,1,0},
                          {-.5f,float(height)-.5f,0,1,0,1},{.5f,float(height)-.5f,0,1,1,1}};
        if((i&&(FAILED(d->SetTexture(0,nullptr))||FAILED(d->SetRenderTarget(0,ctx.recovery[i].surface.p))))||
           FAILED(d->SetViewport(&view))||FAILED(d->SetTexture(0,i?ctx.recovery[0].texture.p:source))||
           FAILED(d->SetPixelShader(ctx.recoveryShaders[i].p))||
           FAILED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Quad))))return false;
    }
    return true;
}
inline Result evaluate(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,UINT fullWidth,UINT fullHeight,int seedX,int seedY,bool follow=false,bool previousBounds=false,unsigned maximumExtentPercent=80,bool recoverThermal=false,bool provisional=false,bool stayOnPane=false){
    ctx.pending=false; // An unselected probe cannot evict the confirmed lens footprint.
    Result out;
    auto check=[&](HRESULT hr,const char* stage){if(FAILED(hr)){out.hr=hr;out.stage=stage;return false;}return true;};
    auto reject=[&](const char* stage){out.hr=D3DERR_NOTAVAILABLE;out.stage=stage;};
    if(!d||!source||!fullWidth||!fullHeight||uint64_t(fullWidth)*fullHeight>4194304u||seedX<0||seedY<0||UINT(seedX)>=fullWidth||UINT(seedY)>=fullHeight){out.hr=E_INVALIDARG;out.stage="seed_runs_input";return out;}
    if(ctx.device&&ctx.device!=d)ctx.reset_all();
    for(auto& group:ctx.levels)for(auto* l:group)if(l->texture.p==source){out.hr=E_INVALIDARG;out.stage="seed_runs_source_alias";return out;}
    coverage::Ref<IDirect3DSurface9> input,targets[4],depth;
    coverage::Ref<IDirect3D9> api;
    D3DSURFACE_DESC desc{},native{},dd{};
    D3DCAPS9 caps{};
    D3DVIEWPORT9 savedViewport{};
    RECT savedScissor{};
    DWORD savedScissorEnabled=FALSE;
    float savedConstants[8]{};
    if(!check(source->GetSurfaceLevel(0,input.out()),"seed_runs_input_surface")||
       !check(input.p->GetDesc(&desc),"seed_runs_input_desc")||!check(d->GetDeviceCaps(&caps),"seed_runs_caps"))return out;
    if(desc.Width!=fullWidth||desc.Height!=fullHeight||desc.Format!=D3DFMT_A8R8G8B8||desc.MultiSampleType!=D3DMULTISAMPLE_NONE||caps.PixelShaderVersion<D3DPS_VERSION(3,0)){
        reject("seed_runs_source_domain");return out;
    }
    const UINT slots=(std::min)(4u,UINT(caps.NumSimultaneousRTs));
    if(!slots){reject("seed_runs_no_targets");return out;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"seed_runs_get_target"))return out;}
    HRESULT h=d->GetDepthStencilSurface(depth.out());
    if(h!=D3DERR_NOTFOUND&&!check(h,"seed_runs_get_depth"))return out;
    if(!targets[0].p||!check(targets[0].p->GetDesc(&native),"seed_runs_native_desc"))return out;
    if(native.Width!=fullWidth||native.Height!=fullHeight||native.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("seed_runs_native_domain");return out;}
    // Keep the actual native DS attached, including during reduction draws.
    if(depth.p){
        if(!check(depth.p->GetDesc(&dd),"seed_runs_depth_desc"))return out;
        if(dd.Width<fullWidth||dd.Height<fullHeight||dd.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("seed_runs_depth_domain");return out;}
    }
    D3DDEVICE_CREATION_PARAMETERS creation{};
    D3DDISPLAYMODE display{};
    if(!check(d->GetDirect3D(api.out()),"seed_runs_api")||!check(d->GetCreationParameters(&creation),"seed_runs_creation")||
       !check(api.p->GetAdapterDisplayMode(creation.AdapterOrdinal,&display),"seed_runs_display"))return out;
    if(!check(api.p->CheckDeviceFormat(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DUSAGE_RENDERTARGET,D3DRTYPE_TEXTURE,D3DFMT_A32B32G32R32F),"seed_runs_float_support"))return out;
    if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A32B32G32R32F,dd.Format),"seed_runs_depth_match"))return out;
    if(ctx.width!=fullWidth||ctx.height!=fullHeight||ctx.levels[0].empty()){
        previousBounds=false;ctx.reset_default();ctx.device=d;
        try{
            for(unsigned i=0;i<2;++i){
                if(!check(d->CreateTexture(1,1,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,ctx.lastVisible[i].out(),nullptr),"seed_runs_history_texture")||
                   !check(ctx.lastVisible[i].p->GetSurfaceLevel(0,ctx.lastVisibleSurface[i].out()),"seed_runs_history_surface")){ctx.reset_default();return out;}
            }
            for(unsigned group=0;group<4;++group){
                UINT w=group<2?fullWidth:1,hgt=fullHeight;
                do{
                    if(group<2)w=(w+15)/16;else hgt=(hgt+15)/16;
                    auto* l=new Context::Level;
                    try{ctx.levels[group].push_back(l);}catch(...){delete l;throw;}
                    l->width=w;l->height=hgt;
                    if(!check(d->CreateTexture(w,hgt,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,l->texture.out(),nullptr),"seed_runs_create_level")||
                       !check(l->texture.p->GetSurfaceLevel(0,l->surface.out()),"seed_runs_level_surface")){ctx.reset_default();return out;}
                }while(group<2?w>1:hgt>1);
            }
        }catch(...){out.hr=E_OUTOFMEMORY;out.stage="seed_runs_allocate";ctx.reset_default();return out;}
        ctx.width=fullWidth;ctx.height=fullHeight;
    }
    const BYTE* firstCode[4]{SeedRunsNearestFirstPS,SeedRunsRunFirstPS,SeedRunsChainFirstPS,SeedRunsBoundsFirstPS};
    const BYTE* mergeCode[4]{SeedRunsNearestMergePS,SeedRunsRunMergePS,SeedRunsChainMergePS,SeedRunsBoundsMergePS};
    for(unsigned g=0;g<4;++g){
        if((!ctx.first[g].p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(firstCode[g]),ctx.first[g].out()),"seed_runs_first_ps"))||
           (!ctx.merge[g].p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(mergeCode[g]),ctx.merge[g].out()),"seed_runs_merge_ps")))return out;
    }
    if(!ctx.state.p&&!check(d->CreateStateBlock(D3DSBT_ALL,ctx.state.out()),"seed_runs_create_state"))return out;
    if(!check(d->GetViewport(&savedViewport),"seed_runs_viewport")||!check(d->GetScissorRect(&savedScissor),"seed_runs_scissor")||
       !check(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&savedScissorEnabled),"seed_runs_scissor_enabled")||
       !check(d->GetPixelShaderConstantF(0,savedConstants,2),"seed_runs_constant")||!check(ctx.state.p->Capture(),"seed_runs_capture"))return out;
    bool ready=true;
    // A previously consumed bounds texture may still occupy any pixel sampler.
    for(UINT i=0;i<16&&ready;++i)ready=check(d->SetTexture(i,nullptr),"seed_runs_unbind_sampler");
    for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"seed_runs_detach_mrt");
    ready=ready&&check(d->SetVertexShader(nullptr),"seed_runs_vs")&&check(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1),"seed_runs_fvf")&&
        check(d->SetStreamSourceFreq(0,1),"seed_runs_frequency")&&check(d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0),"seed_runs_texcoord")&&
        check(d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE),"seed_runs_transform");
    for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DITHERENABLE})
        if(ready)ready=check(d->SetRenderState(s,FALSE),"seed_runs_disable_state");
    ready=ready&&check(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"seed_runs_cull")&&check(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID),"seed_runs_fill")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"seed_runs_colorwrite")&&check(d->SetRenderState(D3DRS_CLIPPLANEENABLE,0),"seed_runs_clipplanes")&&
        check(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu),"seed_runs_multisample_mask");
    for(UINT sampler=0;sampler<(previousBounds?3u:2u)&&ready;++sampler){
        for(auto state:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})if(ready)ready=check(d->SetSamplerState(sampler,state,D3DTEXF_POINT),"seed_runs_filter");
        ready=ready&&check(d->SetSamplerState(sampler,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"seed_runs_mip")&&check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"seed_runs_u")&&
            check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"seed_runs_v")&&check(d->SetSamplerState(sampler,D3DSAMP_SRGBTEXTURE,FALSE),"seed_runs_srgb");
    }
    struct Quad{float x,y,z,w,u,v;};
    for(unsigned group=0;group<4&&ready;++group){
        IDirect3DTexture9* previous=group<2?source:ctx.levels[1].back()->texture.p;
        IDirect3DTexture9* auxiliary=(group==1||(group==2&&follow))?ctx.levels[0].back()->texture.p:group==3?ctx.levels[2].back()->texture.p:nullptr;
        UINT width=group<2?fullWidth:1,height=fullHeight;bool first=true;
        for(auto* l:ctx.levels[group]){
            if(!ready)break;
            const bool finalFollowBox=follow&&previousBounds&&group==3&&l->height==1;
            const bool localAnchor=stayOnPane&&follow&&previousBounds;
            if(localAnchor&&group==0&&first){
                ready=check(d->SetTexture(2,ctx.lastVisible[ctx.committedSlot].p),"seed_runs_pane_anchor");
                if(!ready)break;
            }
            if(previousBounds&&group==2){
                // This texture contains association metadata, never renderable mask pixels.
                ready=check(d->SetTexture(2,first?ctx.lastVisible[ctx.committedSlot].p:nullptr),"seed_runs_previous_bounds");
                if(!ready)break;
            }else if(previousBounds&&group==3&&(first||finalFollowBox)){
                ready=check(d->SetTexture(2,finalFollowBox?ctx.lastVisible[ctx.committedSlot].p:nullptr),"seed_runs_bounds_association");
                if(!ready)break;
            }
            const D3DVIEWPORT9 vp{0,0,l->width,l->height,0,1};
            const float anchorMode=localAnchor&&(group==0||group==2)?4.f:
                finalFollowBox?3.f:group==2&&follow?(previousBounds?2.f:1.f):0.f;
            const float c[8]{float(width),float(height),float(fullWidth),float(fullHeight),
                float(seedX),float(seedY),group==1&&l->width==1?1.f:0.f,anchorMode};
            ready=check(d->SetTexture(0,nullptr),"seed_runs_unbind_source")&&check(d->SetTexture(1,nullptr),"seed_runs_unbind_auxiliary")&&
                check(d->SetRenderTarget(0,l->surface.p),"seed_runs_target")&&check(d->SetViewport(&vp),"seed_runs_reduction_view")&&
                check(d->SetTexture(0,previous),"seed_runs_source")&&check(d->SetTexture(1,first||finalFollowBox?auxiliary:nullptr),"seed_runs_auxiliary")&&
                check(d->SetPixelShader(first?ctx.first[group].p:ctx.merge[group].p),"seed_runs_ps")&&check(d->SetPixelShaderConstantF(0,c,2),"seed_runs_constants");
            const Quad q[]={{-.5f,-.5f,0,1,0,0},{float(l->width)-.5f,-.5f,0,1,1,0},{-.5f,float(l->height)-.5f,0,1,0,1},{float(l->width)-.5f,float(l->height)-.5f,0,1,1,1}};
            if(ready)ready=check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"seed_runs_draw");
            previous=l->texture.p;width=l->width;height=l->height;first=false;
        }
    }
    const UINT pct=maximumExtentPercent>=1&&maximumExtentPercent<=85?maximumExtentPercent:80;
    const UINT limit=(std::min)(savedViewport.Width,savedViewport.Height)*pct/100;
    const bool recovered=ready&&follow&&previousBounds&&recoverThermal&&recover_bounds(d,ctx,source,savedViewport,limit);
    if(ready){
        // Reuse the bounds PS for a single point-sized update. A failed or
        // fully hidden current region does not erase the last confirmed hint.
        const bool refreshCurrent=follow&&previousBounds&&!provisional;
        const float control[8]{float(savedViewport.X),float(savedViewport.Y),float(savedViewport.X+savedViewport.Width),float(savedViewport.Y+savedViewport.Height),
                               float(limit),0,0,refreshCurrent?-1.f:-2.f};
        const D3DVIEWPORT9 vp{0,0,1,1,0,1};
        const Quad q[]={{-.5f,-.5f,0,1,0,0},{.5f,-.5f,0,1,1,0},{-.5f,.5f,0,1,0,1},{.5f,.5f,0,1,1,1}};
        // Refresh an established key in place so discard preserves its last
        // visible bounds. Isolate every exploratory draw until commit().
        ctx.pendingSlot=refreshCurrent?ctx.committedSlot:1u-ctx.committedSlot;
        ctx.sortHints[ctx.pendingSlot]={};
        if(previousBounds)ready=check(d->SetTexture(2,nullptr),"seed_runs_detach_history_input");
        ready=ready&&check(d->SetTexture(0,nullptr),"seed_runs_history_unbind")&&
            check(d->SetTexture(1,nullptr),"seed_runs_history_aux_unbind")&&
            check(d->SetRenderTarget(0,ctx.lastVisibleSurface[ctx.pendingSlot].p),"seed_runs_history_target")&&
            check(d->SetViewport(&vp),"seed_runs_history_view")&&
            check(d->SetTexture(0,ctx.levels[3].back()->texture.p),"seed_runs_history_current")&&
            check(d->SetPixelShader(ctx.merge[3].p),"seed_runs_history_ps")&&
            check(d->SetPixelShaderConstantF(0,control,2),"seed_runs_history_constants")&&
            check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"seed_runs_history_update");
    }
    HRESULT restoration=S_OK;
    auto put=[&](HRESULT hr){if(FAILED(hr)&&SUCCEEDED(restoration))restoration=hr;};
    if(previousBounds)put(d->SetTexture(2,nullptr));
    put(d->SetTexture(0,nullptr));put(d->SetTexture(1,nullptr));
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,nullptr));
    put(d->SetRenderTarget(0,targets[0].p));
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,targets[i].p));
    put(ctx.state.p->Apply());put(d->SetPixelShaderConstantF(0,savedConstants,2));put(d->SetViewport(&savedViewport));
    put(d->SetScissorRect(&savedScissor));put(d->SetRenderState(D3DRS_SCISSORTESTENABLE,savedScissorEnabled));
    out.restored=SUCCEEDED(restoration);
    if(!out.restored){out.hr=restoration;out.stage="seed_runs_restore_failed";return out;}
    if(!ready)return out;
    ctx.pending=true;
    out.rows=ctx.levels[1].back()->texture.p;out.bounds=ctx.levels[3].back()->texture.p;out.eligible=true;out.hr=S_OK;out.stage="seed_runs_current_gpu";
    if(recovered)out.recoveryBounds=ctx.recovery[1].texture.p;
    return out;
}
} // namespace gpu_seed_runs
