#pragma once
#include "coverage.hpp"
#include "retained_ps_id.hpp"

// New-route observation only. This is current depth/stencil visibility, not
// material/lens identity or a clean-world surface. The legacy route is separate.
namespace visible_coverage {
using coverage::Ref;
using coverage::Result;
using coverage::DrawArgs;
using coverage::Image;
enum class FailPoint { none, after_target, before_draw, after_draw };
struct Proof {
    // Unknown wrappers can override ZWRITE even when the caller disables it.
    bool directNativeDevice=false;
    // Replacing the PS preserves depth only if original PS does not write DEPTH.
    bool originalClipDepth=false;
    // Alternative: same current PS program, with only final COLOR0 replaced.
    const bf2oe_ps_id::Prepared* retained=nullptr;
};
struct Context {
    Ref<IDirect3DTexture9> texture; // Non-MSAA current visible GPU sampling.
    Ref<IDirect3DSurface9> target,resolve,system;
    Ref<IDirect3DPixelShader9> pixel;
    UINT width=0,height=0;
    D3DMULTISAMPLE_TYPE samples=D3DMULTISAMPLE_NONE;
    DWORD quality=0;
    void reset_default(){system.reset();resolve.reset();target.reset();texture.reset();width=height=0;samples=D3DMULTISAMPLE_NONE;quality=0;}
    void reset_all(){reset_default();pixel.reset();}
};
inline HRESULT prepare(IDirect3DDevice9* d,Context& c,const D3DSURFACE_DESC& desc){
    if(c.target.p&&c.width==desc.Width&&c.height==desc.Height&&c.samples==desc.MultiSampleType&&c.quality==desc.MultiSampleQuality)return S_OK;
    c.reset_default();c.width=desc.Width;c.height=desc.Height;c.samples=desc.MultiSampleType;c.quality=desc.MultiSampleQuality;
    HRESULT hr=S_OK;
    if(c.samples==D3DMULTISAMPLE_NONE){
        hr=d->CreateTexture(c.width,c.height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,c.texture.out(),nullptr);
        if(SUCCEEDED(hr))hr=c.texture.p->GetSurfaceLevel(0,c.target.out());
    }else hr=d->CreateRenderTarget(c.width,c.height,D3DFMT_A8R8G8B8,c.samples,c.quality,FALSE,c.target.out(),nullptr);
    if(SUCCEEDED(hr)&&c.samples!=D3DMULTISAMPLE_NONE)hr=d->CreateRenderTarget(c.width,c.height,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,c.resolve.out(),nullptr);
    // GPU-only initial proof and steady follow never need a full CPU image.
    // Allocate SYSTEMMEM lazily in readback, retaining it for later fallbacks.
    if(FAILED(hr))c.reset_default();return hr;
}
inline Result capture(IDirect3DDevice9* d,Context& ctx,const DrawArgs& args,const Proof& proof,bool visibility=true,UINT id=1,FailPoint fail=FailPoint::none){
    Result r;
    auto check=[&](HRESULT h,const char* stage){if(FAILED(h)){r.hr=h;r.stage=stage;return false;}return true;};
    if(!proof.directNativeDevice||(!proof.originalClipDepth&&!proof.retained)){r.hr=S_FALSE;r.stage="visible_native_domain_or_clip_depth_unproven";return r;}
    if(!d||!args.vertices||!args.primitives||!id||id>254){r.hr=E_INVALIDARG;r.stage="visible_input";return r;}
    float retainedConstant[4]{};UINT idConstant=0;IDirect3DPixelShader9* idShader=nullptr;
    if(proof.retained){
        Ref<IDirect3DPixelShader9> current;
        if(!*proof.retained||proof.retained->device!=d){r.hr=S_FALSE;r.stage="visible_retained_ticket_invalid";return r;}
        if(!check(d->GetPixelShader(current.out()),"visible_retained_current_ps"))return r;
        if(current.p!=proof.retained->original.p){r.hr=S_FALSE;r.stage="visible_retained_shader_changed";return r;}
        idConstant=proof.retained->constant;idShader=proof.retained->patched.p;
        if(!check(d->GetPixelShaderConstantF(idConstant,retainedConstant,1),"visible_retained_constant"))return r;
    }
    D3DCAPS9 caps{};Ref<IDirect3DSurface9> targets[4],depth;Ref<IDirect3DStateBlock9> state;
    D3DVIEWPORT9 viewport{};RECT scissor{};D3DSURFACE_DESC td{},dd{};DWORD z=0,zfunc=0;
    if(!check(d->GetDeviceCaps(&caps),"visible_caps"))return r;
    const UINT slots=caps.NumSimultaneousRTs<4?caps.NumSimultaneousRTs:4;
    if(!slots){r.hr=S_FALSE;r.stage="visible_no_targets";return r;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"visible_get_target"))return r;}
    const HRESULT dh=d->GetDepthStencilSurface(depth.out());
    if(dh==D3DERR_NOTFOUND){r.hr=S_FALSE;r.stage="visible_no_current_depth";return r;}
    if(!check(dh,"visible_get_depth"))return r;
    if(!depth.p||!targets[0].p){r.hr=S_FALSE;r.stage="visible_missing_current_surface";return r;}
    if(!check(targets[0].p->GetDesc(&td),"visible_target_desc")||!check(depth.p->GetDesc(&dd),"visible_depth_desc")||
       !check(d->GetViewport(&viewport),"visible_viewport")||!check(d->GetScissorRect(&scissor),"visible_scissor")||
       !check(d->GetRenderState(D3DRS_ZENABLE,&z),"visible_z_enable")||!check(d->GetRenderState(D3DRS_ZFUNC,&zfunc),"visible_z_func"))return r;
    if(!td.Width||!td.Height||uint64_t(td.Width)*td.Height>4194304u||
       td.Width!=dd.Width||td.Height!=dd.Height||td.MultiSampleType!=dd.MultiSampleType||td.MultiSampleQuality!=dd.MultiSampleQuality||
       z!=D3DZB_TRUE||(zfunc!=D3DCMP_LESS&&zfunc!=D3DCMP_LESSEQUAL)){
        r.hr=S_FALSE;r.stage="visible_current_depth_contract_unavailable";return r;
    }
    Ref<IDirect3D9> api;D3DDEVICE_CREATION_PARAMETERS creation{};D3DDISPLAYMODE display{};
    if(!check(d->GetDirect3D(api.out()),"visible_get_api")||!api.p||
       !check(d->GetCreationParameters(&creation),"visible_creation")||!check(d->GetDisplayMode(0,&display),"visible_display_mode"))return r;
    const HRESULT match=api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A8R8G8B8,dd.Format);
    if(match==D3DERR_NOTAVAILABLE){r.hr=S_FALSE;r.stage="visible_native_depth_format_mismatch";return r;}
    if(!check(match,"visible_depth_format_check"))return r;
    if(!check(prepare(d,ctx,td),"visible_create_matched_target"))return r;
    if(!proof.retained&&!ctx.pixel.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(CoverageIDPS),ctx.pixel.out()),"visible_create_id_ps"))return r;
    if(!idShader)idShader=ctx.pixel.p;
    if(!check(d->CreateStateBlock(D3DSBT_ALL,state.out()),"visible_stateblock"))return r;
    // Do NOT call SetDepthStencilSurface, even to restore the same pointer:
    // DISCARD=TRUE native depth can become invalid when switched away.
    bool ready=true;for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"visible_detach_mrt");
    ready=ready&&check(d->SetRenderTarget(0,ctx.target.p),"visible_set_target");
    if(ready&&fail==FailPoint::after_target){ready=false;r.hr=E_FAIL;r.stage="visible_injected_after_target";}
    if(ready){D3DVIEWPORT9 full{0,0,ctx.width,ctx.height,0,1};
        ready=check(d->SetViewport(&full),"visible_clear_viewport")&&check(d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE),"visible_clear_scissor")&&
            check(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0),"visible_clear_color_only")&&
            check(state.p->Apply(),"visible_reapply_state")&&check(d->SetViewport(&viewport),"visible_draw_viewport")&&check(d->SetScissorRect(&scissor),"visible_draw_scissor");}
    const float color[4]{float(id)/255.f,0,0,1};
    ready=ready&&check(d->SetPixelShader(idShader),"visible_id_ps")&&check(d->SetPixelShaderConstantF(idConstant,color,1),"visible_id")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"visible_color_write")&&check(d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE),"visible_srgb")&&
        check(d->SetRenderState(D3DRS_DITHERENABLE,FALSE),"visible_dither")&&check(d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE),"visible_alpha_test")&&
        check(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE),"visible_alpha_blend")&&check(d->SetRenderState(D3DRS_FOGENABLE,FALSE),"visible_fog")&&
        check(d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE),"visible_no_z_write")&&check(d->SetRenderState(D3DRS_STENCILWRITEMASK,0),"visible_no_stencil_write");
    if(ready&&!visibility)ready=check(d->SetRenderState(D3DRS_ZENABLE,FALSE),"visible_raw_no_z_test")&&
        check(d->SetRenderState(D3DRS_STENCILENABLE,FALSE),"visible_raw_no_stencil_test");
    for(auto rs:{D3DRS_STENCILFAIL,D3DRS_STENCILZFAIL,D3DRS_STENCILPASS,D3DRS_CCW_STENCILFAIL,D3DRS_CCW_STENCILZFAIL,D3DRS_CCW_STENCILPASS})
        if(ready)ready=check(d->SetRenderState(rs,D3DSTENCILOP_KEEP),"visible_stencil_keep");
    // Original ZENABLE/ZFUNC, depth bias, current DS, stencil comparisons,
    // viewport/scissor, VS/constants/declaration/streams/cull/MSAA remain current.
    if(ready&&fail==FailPoint::before_draw){ready=false;r.hr=E_FAIL;r.stage="visible_injected_before_draw";}
    if(ready){r.captured=check(d->DrawIndexedPrimitive(args.type,args.base,args.minimum,args.vertices,args.first,args.primitives),"visible_draw");
        if(r.captured){r.stage="visible_captured";if(fail==FailPoint::after_draw){r.hr=E_FAIL;r.stage="visible_injected_after_draw";}}}
    HRESULT restored=S_OK;auto restore=[&](HRESULT h){if(FAILED(h)&&SUCCEEDED(restored))restored=h;};
    for(UINT i=1;i<slots;++i)restore(d->SetRenderTarget(i,nullptr));
    restore(d->SetRenderTarget(0,targets[0].p));for(UINT i=1;i<slots;++i)restore(d->SetRenderTarget(i,targets[i].p));
    restore(state.p->Apply());restore(d->SetViewport(&viewport));restore(d->SetScissorRect(&scissor));
    if(proof.retained)restore(d->SetPixelShaderConstantF(idConstant,retainedConstant,1));
    r.restored=SUCCEEDED(restored);if(!r.restored){r.hr=restored;r.stage="visible_restore_failed";}return r;
}
inline Result readback(IDirect3DDevice9* d,Context& ctx,Image& image){
    Result r;image={};if(!d||!ctx.target.p||!ctx.width||!ctx.height){r.hr=E_INVALIDARG;r.stage="visible_read_input";return r;}
    if(!ctx.system.p){
        r.hr=d->CreateOffscreenPlainSurface(ctx.width,ctx.height,D3DFMT_A8R8G8B8,
            D3DPOOL_SYSTEMMEM,ctx.system.out(),nullptr);
        if(FAILED(r.hr)){ctx.system.reset();r.stage="visible_create_readback";return r;}
    }
    IDirect3DSurface9* input=ctx.target.p;
    if(ctx.resolve.p){r.hr=d->StretchRect(ctx.target.p,nullptr,ctx.resolve.p,nullptr,D3DTEXF_NONE);if(FAILED(r.hr)){r.stage="visible_resolve";return r;}input=ctx.resolve.p;}
    r.hr=d->GetRenderTargetData(input,ctx.system.p);if(FAILED(r.hr)){r.stage="visible_readback";return r;}
    D3DLOCKED_RECT lock{};r.hr=ctx.system.p->LockRect(&lock,nullptr,D3DLOCK_READONLY);if(FAILED(r.hr)){r.stage="visible_lock";return r;}
    try{image.width=ctx.width;image.height=ctx.height;image.argb.resize(size_t(ctx.width)*ctx.height);
        for(UINT y=0;y<ctx.height;++y)memcpy(image.argb.data()+size_t(y)*ctx.width,static_cast<const unsigned char*>(lock.pBits)+size_t(y)*lock.Pitch,size_t(ctx.width)*4);
    }catch(...){ctx.system.p->UnlockRect();throw;}
    r.hr=ctx.system.p->UnlockRect();r.captured=SUCCEEDED(r.hr);r.stage=r.captured?"visible_readback_complete":"visible_unlock";return r;
}
}
