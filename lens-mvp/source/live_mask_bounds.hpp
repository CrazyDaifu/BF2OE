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
#include "gpu_surface_budget.hpp"
#include "live_bounds_first_shader.hpp"
#include "aperture_components_shader.hpp"
#include "live_bounds_merge_shader.hpp"

// Current-draw bounds only, not a connected-component or lens identity proof.
// Caller admits this path only after whole-component/identity validation.
// No readback, no CPU mask construction, and no depth-stencil binding changes.
namespace live_mask_bounds {
struct Result {
    IDirect3DTexture9* texture=nullptr; // Borrowed until next evaluate/reset.
    bool eligible=false,restored=true;
    HRESULT hr=S_FALSE;
    const char* stage="live_bounds_not_started";
};
struct Context {
    struct Level {
        coverage::Ref<IDirect3DTexture9> texture;
        coverage::Ref<IDirect3DSurface9> surface;
        UINT width=0,height=0;
    };
    std::vector<Level*> levels;
    Level winners[2],selected;
    UINT previous=0;
    bool multi=false,formatChecked=false;
    D3DFORMAT matchedDepth=D3DFMT_UNKNOWN;
    coverage::Ref<IDirect3DPixelShader9> components;
    coverage::Ref<IDirect3DPixelShader9> first,merge;
    coverage::Ref<IDirect3DStateBlock9> state;
    IDirect3DDevice9* device=nullptr;
    UINT width=0,height=0;
    Context()=default;
    Context(const Context&)=delete;
    Context& operator=(const Context&)=delete;
    ~Context(){reset_all();}
    void reset_default(){
        for(auto p:{&winners[0],&winners[1],&selected}){p->surface.reset();p->texture.reset();}
        previous=0;multi=false;formatChecked=false;matchedDepth=D3DFMT_UNKNOWN;
        for(auto* l:levels)delete l;levels.clear();state.reset();width=height=0;}
    void reset_all(){reset_default();components.reset();first.reset();merge.reset();device=nullptr;}
};
inline Result prepare(IDirect3DDevice9* d,Context& ctx,UINT fullWidth,UINT fullHeight,bool multi=false){
    Result out;
    if(ctx.device&&ctx.device!=d)ctx.reset_all();
    auto check=[&](HRESULT hr,const char* stage){if(FAILED(hr)){out.hr=hr;out.stage=stage;return false;}return true;};
    if(ctx.multi!=multi||ctx.width!=fullWidth||ctx.height!=fullHeight||ctx.levels.empty()){
        D3DCAPS9 caps{};
        using namespace bf2oe_gpu_surface;
        if(!d||FAILED(d->GetDeviceCaps(&caps))||!allows(caps,fullWidth,fullHeight,4,0,ColorTargetBudget)){
            out.hr=D3DERR_NOTAVAILABLE;out.stage="live_bounds_texture_limits";return out;
        }
        // Count the actual float4 reduction targets rather than the dimensions
        // of the input texture, which this context does not allocate.
        const std::uint64_t boundsBudget=(multi?48:12)*MiB;
        const UINT factor=multi?2:1;
        std::uint64_t allocated=0;
        UINT w=fullWidth,hgt=fullHeight;
        do{
            w=(w-1)/4+1;hgt=(hgt-1)/4+1;
            if(!allows(caps,w*factor,hgt*factor,16,allocated,boundsBudget)){
                out.hr=D3DERR_NOTAVAILABLE;out.stage="live_bounds_target_budget";return out;
            }
            allocated+=std::uint64_t(w)*hgt*16*factor*factor;
        }while(w>1||hgt>1);
        ctx.reset_default();ctx.device=d;
        try{
            w=fullWidth;hgt=fullHeight;
            do{
                w=(w-1)/4+1;hgt=(hgt-1)/4+1;
                auto* l=new Context::Level;
                try{ctx.levels.push_back(l);}catch(...){delete l;throw;}
                l->width=w*factor;l->height=hgt*factor;
                if(!check(d->CreateTexture(l->width,l->height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,D3DPOOL_DEFAULT,l->texture.out(),nullptr),"live_bounds_create_level")||
                   !check(l->texture.p->GetSurfaceLevel(0,l->surface.out()),"live_bounds_level_surface")){ctx.reset_default();return out;}
            }while(w>1||hgt>1);
        }catch(...){out.hr=E_OUTOFMEMORY;out.stage="live_bounds_allocate";ctx.reset_default();return out;}
        if(multi)for(auto p:{&ctx.winners[0],&ctx.winners[1],&ctx.selected}){
            if(!check(d->CreateTexture(1,1,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,
                    D3DPOOL_DEFAULT,p->texture.out(),nullptr),"selection_create")||
               !check(p->texture.p->GetSurfaceLevel(0,p->surface.out()),"selection_surface")){
                ctx.reset_default();return out;
            }
        }
        ctx.multi=multi;ctx.width=fullWidth;ctx.height=fullHeight;
    }
    if(multi){
        if(!ctx.components.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(AperturecomponentsPS),
            ctx.components.out()),"components_ps"))return out;
        out.hr=S_OK;return out;
    }
    if((!ctx.first.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(LiveBoundsFirstPS),ctx.first.out()),"live_bounds_first_ps"))||
       (!ctx.merge.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(LiveBoundsMergePS),ctx.merge.out()),"live_bounds_merge_ps")))return out;
    out.hr=S_OK;
    return out;
}
struct PaneSet {
    UINT eligible=0;
    float ranks[4]{};
    IDirect3DTexture9* rows=nullptr;
    IDirect3DTexture9* box=nullptr;
    bool preferOpening=false;
    float confidence[4]{};
};
inline Result evaluate(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* source,UINT fullWidth,UINT fullHeight,
                       UINT lanes=0,UINT percent=0,bool continuity=false,IDirect3DSurface9* resolved=nullptr,bool insideCapture=false,const PaneSet* panes=nullptr){
    Result out;
    auto check=[&](HRESULT hr,const char* stage){if(FAILED(hr)){out.hr=hr;out.stage=stage;return false;}return true;};
    auto reject=[&](const char* stage){out.hr=D3DERR_NOTAVAILABLE;out.stage=stage;};
    if(!d||!source||!fullWidth||!fullHeight){out.hr=E_INVALIDARG;out.stage="live_bounds_input";return out;}
    if(ctx.device&&ctx.device!=d)ctx.reset_all();
    for(auto* l:ctx.levels)if(l->texture.p==source){out.hr=E_INVALIDARG;out.stage="live_bounds_source_alias";return out;}
    coverage::Ref<IDirect3DSurface9> input,targets[4],depth;
    coverage::Ref<IDirect3D9> api;
    D3DSURFACE_DESC desc{},native{},dd{};
    D3DCAPS9 caps{};
    D3DVIEWPORT9 savedViewport{};
    RECT savedScissor{};
    DWORD savedScissorEnabled=FALSE;
    coverage::Ref<IDirect3DVertexDeclaration9> savedDeclaration;
    float savedC0[4]{};
    if(!check(source->GetSurfaceLevel(0,input.out()),"live_bounds_input_surface")||
       !check(input.p->GetDesc(&desc),"live_bounds_input_desc")||!check(d->GetDeviceCaps(&caps),"live_bounds_caps"))return out;
    if(desc.Width!=fullWidth||desc.Height!=fullHeight||desc.Format!=D3DFMT_A8R8G8B8||desc.MultiSampleType!=D3DMULTISAMPLE_NONE||caps.PixelShaderVersion<D3DPS_VERSION(3,0)){
        reject("live_bounds_source_domain");return out;
    }
    const UINT slots=(std::min)(4u,UINT(caps.NumSimultaneousRTs));
    if(!slots){reject("live_bounds_no_targets");return out;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"live_bounds_get_target"))return out;}
    HRESULT h=d->GetDepthStencilSurface(depth.out());
    if(h!=D3DERR_NOTFOUND&&!check(h,"live_bounds_get_depth"))return out;
    if(!targets[0].p||!check(targets[0].p->GetDesc(&native),"live_bounds_native_desc"))return out;
    if(native.Width!=fullWidth||native.Height!=fullHeight||native.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("live_bounds_native_domain");return out;}
    // Keep the actual native DS attached, including during reduction draws.
    if(depth.p){
        if(!check(depth.p->GetDesc(&dd),"live_bounds_depth_desc"))return out;
        if(dd.Width<fullWidth||dd.Height<fullHeight||dd.MultiSampleType!=D3DMULTISAMPLE_NONE){reject("live_bounds_depth_domain");return out;}
    }
    // Adapter and format capabilities survive draws, never a device reset.
    // Target identity, dimensions, MRT, depth and viewport stay live checks.
    const auto depthFormat=depth.p?dd.Format:D3DFMT_UNKNOWN;
    if(!ctx.formatChecked||ctx.matchedDepth!=depthFormat){
        D3DDEVICE_CREATION_PARAMETERS creation{};
        D3DDISPLAYMODE display{};
        if(!check(d->GetDirect3D(api.out()),"live_bounds_api")||!check(d->GetCreationParameters(&creation),"live_bounds_creation")||
           !check(d->GetDisplayMode(0,&display),"live_bounds_display"))return out;
        if(!check(api.p->CheckDeviceFormat(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DUSAGE_RENDERTARGET,D3DRTYPE_TEXTURE,D3DFMT_A32B32G32R32F),"live_bounds_float_support"))return out;
        if(depth.p&&!check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A32B32G32R32F,dd.Format),"live_bounds_depth_match"))return out;
    }
    if(lanes&&(!resolved||lanes>4||!percent||percent>85)){reject("invalid_component_input");return out;}
    const auto prepared=prepare(d,ctx,fullWidth,fullHeight,lanes!=0);
    if(FAILED(prepared.hr))return prepared;
    ctx.matchedDepth=depthFormat;ctx.formatChecked=true;
    // A single native sheet can reduce before its capture restores the
    // device. Standalone and competing reductions own their own state.
    if(panes&&(!lanes||!panes->eligible||!panes->rows||!panes->box)){reject("invalid_pane_inputs");return out;}
    if(insideCapture&&lanes){reject("invalid_nested_components");return out;}
    if(!insideCapture){
        if(!ctx.state.p&&!check(d->CreateStateBlock(D3DSBT_ALL,ctx.state.out()),"live_bounds_create_state"))return out;
        if(!check(d->GetVertexDeclaration(savedDeclaration.out()),"bounds_original_decl")||
           !check(d->GetViewport(&savedViewport),"live_bounds_viewport")||!check(d->GetScissorRect(&savedScissor),"live_bounds_scissor")||
           !check(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&savedScissorEnabled),"live_bounds_scissor_enabled")||
           !check(d->GetPixelShaderConstantF(0,savedC0,1),"live_bounds_constant")||!check(ctx.state.p->Capture(),"live_bounds_capture"))return out;
    }
    bool ready=true;
    // A previously consumed bounds texture may still occupy any pixel sampler.
    for(UINT i=0;i<16&&ready;++i)ready=check(d->SetTexture(i,nullptr),"live_bounds_unbind_sampler");
    for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"live_bounds_detach_mrt");
    ready=ready&&check(d->SetVertexShader(nullptr),"live_bounds_vs")&&check(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1),"live_bounds_fvf")&&
        check(d->SetStreamSourceFreq(0,1),"live_bounds_frequency")&&check(d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0),"live_bounds_texcoord")&&
        check(d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE),"live_bounds_transform");
    for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DITHERENABLE})
        if(ready)ready=check(d->SetRenderState(s,FALSE),"live_bounds_disable_state");
    ready=ready&&check(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"live_bounds_cull")&&check(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID),"live_bounds_fill")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"live_bounds_colorwrite")&&check(d->SetRenderState(D3DRS_CLIPPLANEENABLE,0),"live_bounds_clipplanes")&&
        check(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu),"live_bounds_multisample_mask");
    for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})if(ready)ready=check(d->SetSamplerState(0,s,D3DTEXF_POINT),"live_bounds_filter");
    ready=ready&&check(d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"live_bounds_mip")&&check(d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"live_bounds_u")&&
        check(d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"live_bounds_v")&&check(d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE),"live_bounds_srgb");
    IDirect3DTexture9* previous=source;
    UINT width=fullWidth,height=fullHeight;bool first=true;
    struct Quad{float x,y,z,w,u,v;};
    if(lanes){
        for(UINT slot=1;slot<=4&&ready;++slot){
            for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})
                ready=ready&&check(d->SetSamplerState(slot,s,D3DTEXF_POINT),"component_filter");
            ready=ready&&check(d->SetSamplerState(slot,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"component_mip")&&
                check(d->SetSamplerState(slot,D3DSAMP_SRGBTEXTURE,FALSE),"component_linear");
        }
        float roles[]={1,1,1,1,0,0,0,0,0,1,2,3};
        if(panes){
            for(UINT k=0;k<4;++k){
                // Pack the ranking bonus into a positive eligibility value.
                roles[k]=(panes->eligible&(1u<<k))?1.f+.10f*panes->confidence[k]:0.f;
                roles[8+k]=panes->ranks[k];
            }
            roles[4]=panes->preferOpening?2.f:1.f;
        }
        ready=ready&&check(d->SetPixelShader(ctx.components.p),"components_shader")&&
            check(d->SetPixelShaderConstantF(2,roles,3),"pane_roles")&&
            check(d->SetTexture(3,panes?panes->rows:source),"pane_runs")&&
            check(d->SetTexture(4,panes?panes->box:source),"pane_box");
        auto pass=[&](UINT stage,IDirect3DSurface9* target,UINT w,UINT h,IDirect3DTexture9* input){
            if(!ready)return;
            const float c[]={float(stage<2?width:fullWidth),float(stage<2?height:fullHeight),w*.5f,h*.5f,
                float(stage),float(lanes),float((std::min)(fullWidth,fullHeight)*percent/100),float(continuity)};
            const D3DVIEWPORT9 vp{0,0,w,h,0,1};
            float x=w-.5f,y=h-.5f;
            const Quad q[]={{-.5f,-.5f,0,1,0,0},{x,-.5f,0,1,1,0},{-.5f,y,0,1,0,1},{x,y,0,1,1,1}};
            ready=check(d->SetRenderTarget(0,target),"component_rt")&&check(d->SetViewport(&vp),"component_view")&&
                check(d->SetTexture(0,input),"component_input")&&check(d->SetPixelShaderConstantF(0,c,2),"component_params")&&
                check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"component_draw");
        };
        for(auto* l:ctx.levels){
            pass(first?0:1,l->surface.p,l->width,l->height,previous);
            previous=l->texture.p;width=l->width;height=l->height;first=false;
        }
        const UINT next=ctx.previous^1;
        ready=ready&&check(d->SetTexture(1,continuity?ctx.winners[ctx.previous].texture.p:source),"previous_identity")&&
            check(d->SetTexture(2,source),"component_coverage");
        pass(2,ctx.winners[next].surface.p,1,1,previous);
        ready=ready&&check(d->SetRenderTarget(0,ctx.selected.surface.p),"component_unbind")&&
            check(d->SetTexture(1,ctx.winners[next].texture.p),"selected_identity");
        pass(3,ctx.selected.surface.p,1,1,previous);
        pass(4,resolved,fullWidth,fullHeight,source);
        if(ready)ctx.previous=next;
    }else for(auto* l:ctx.levels){
        if(!ready)break;
        // The next target is always a different level. Binding RT0 sets
        // its full viewport. The input sampler still holds the prior level.
        const float c[4]{float(width),float(height),float(fullWidth),float(fullHeight)};
        ready=check(d->SetRenderTarget(0,l->surface.p),"live_bounds_target")&&
            check(d->SetTexture(0,previous),"live_bounds_source")&&
            check(d->SetPixelShader(first?ctx.first.p:ctx.merge.p),"live_bounds_ps")&&check(d->SetPixelShaderConstantF(0,c,1),"live_bounds_size");
        const Quad q[]={{-.5f,-.5f,0,1,0,0},{float(l->width)-.5f,-.5f,0,1,1,0},{-.5f,float(l->height)-.5f,0,1,0,1},{float(l->width)-.5f,float(l->height)-.5f,0,1,1,1}};
        if(ready)ready=check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Quad)),"live_bounds_draw");
        previous=l->texture.p;width=l->width;height=l->height;first=false;
    }
    if(insideCapture){
        if(ready){out.texture=ctx.levels.back()->texture.p;out.eligible=true;out.hr=S_OK;out.stage="sheet_bounds";}
        return out;
    }
    HRESULT restoration=S_OK;
    auto put=[&](HRESULT hr){if(FAILED(hr)&&SUCCEEDED(restoration))restoration=hr;};
    put(d->SetTexture(0,nullptr));
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,nullptr));
    put(d->SetRenderTarget(0,targets[0].p));
    for(UINT i=1;i<slots;++i)put(d->SetRenderTarget(i,targets[i].p));
    put(ctx.state.p->Apply());
    if(!savedDeclaration.p)put(d->SetVertexDeclaration(nullptr));
    put(d->SetPixelShaderConstantF(0,savedC0,1));put(d->SetViewport(&savedViewport));
    put(d->SetScissorRect(&savedScissor));put(d->SetRenderState(D3DRS_SCISSORTESTENABLE,savedScissorEnabled));
    out.restored=SUCCEEDED(restoration);
    if(!out.restored){out.hr=restoration;out.stage="live_bounds_restore_failed";return out;}
    if(!ready)return out;
    out.texture=lanes?ctx.selected.texture.p:ctx.levels.back()->texture.p;out.eligible=true;out.hr=S_OK;out.stage="live_bounds_current_gpu";
    return out;
}
} // namespace live_mask_bounds
