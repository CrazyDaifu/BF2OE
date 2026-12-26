#pragma once
#include "coverage.hpp"
#include "gpu_surface_budget.hpp"
#include "live_mask_bounds.hpp"


// D4 already-proven Legacy whole-draw follow capture. Exact ID1 geometry,
// current native VS/cull/scissor, native DS never detached or written.
// Initial GPU-summary path is non-MSAA; other domains keep their original path.
namespace live_mask_capture {
using coverage::Ref;
using coverage::Result;
using coverage::DrawArgs;
using coverage::Image;
enum class FailPoint { none, after_target, before_draw, after_draw };
struct Context {
    Ref<IDirect3DTexture9> texture;Ref<IDirect3DSurface9> target;
    Ref<IDirect3DPixelShader9> pixel;UINT width=0,height=0;
    IDirect3DDevice9* matchedDevice=nullptr;
    D3DFORMAT matchedDepth=D3DFMT_UNKNOWN;
    void reset_default(){matchedDevice=nullptr;matchedDepth=D3DFMT_UNKNOWN;target.reset();texture.reset();width=height=0;}
    void reset_all(){reset_default();pixel.reset();}
};
inline HRESULT prepare(IDirect3DDevice9* d,Context& c,const D3DSURFACE_DESC& desc){
    if(c.texture.p&&c.width==desc.Width&&c.height==desc.Height)return S_OK;
    if(!bf2oe_gpu_surface::allows(d,desc.Width,desc.Height,4,0,bf2oe_gpu_surface::ColorTargetBudget))
        return D3DERR_NOTAVAILABLE;
    c.reset_default();c.width=desc.Width;c.height=desc.Height;
    HRESULT hr=d->CreateTexture(c.width,c.height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,c.texture.out(),nullptr);
    if(SUCCEEDED(hr))hr=c.texture.p->GetSurfaceLevel(0,c.target.out());
    if(FAILED(hr))c.reset_default();return hr;
}
// Only after synchronous model, owner and material verification.
struct ModelDraw {IDirect3DIndexBuffer9* eye=nullptr;bool isolatedSheet=false;UINT lanes=0,counts[4]{},hintChannel=0;};
inline Result capture(IDirect3DDevice9* d,Context& ctx,const DrawArgs& args,bool directNativeDevice,IDirect3DSurface9* expectedTarget,IDirect3DSurface9* expectedDepth,UINT id=1,FailPoint fail=FailPoint::none,const ModelDraw* model=nullptr,live_mask_bounds::Context* bounds=nullptr){
    Result r;
    auto check=[&](HRESULT h,const char* stage){if(FAILED(h)){r.hr=h;r.stage=stage;return false;}return true;};
    if(!directNativeDevice&&!model){r.hr=S_FALSE;r.stage="live_capture_native_domain_or_clip_depth_unproven";return r;}
    if(!d||!args.vertices||!args.primitives||!id||id>254){r.hr=E_INVALIDARG;r.stage="live_capture_input";return r;}
    const UINT idConstant=0;
    D3DCAPS9 caps{};Ref<IDirect3DSurface9> targets[4],depth;Ref<IDirect3DStateBlock9> state;
    D3DVIEWPORT9 viewport{};RECT scissor{};D3DSURFACE_DESC td{},dd{};
    if(!check(d->GetDeviceCaps(&caps),"live_capture_caps"))return r;
    const UINT slots=caps.NumSimultaneousRTs<4?caps.NumSimultaneousRTs:4;
    if(!slots){r.hr=S_FALSE;r.stage="live_capture_no_targets";return r;}
    for(UINT i=0;i<slots;++i){const HRESULT h=d->GetRenderTarget(i,targets[i].out());if(i&&h==D3DERR_NOTFOUND)continue;if(!check(h,"live_capture_get_target"))return r;}
    if(model)for(UINT i=1;i<slots;++i)if(targets[i].p){r.hr=S_FALSE;r.stage="model_mrt";return r;}
    Ref<IDirect3DIndexBuffer9> original;
    if(model&&model->eye&&(!check(d->GetIndices(original.out()),"model_original_indices")||!original.p))return r;
    const HRESULT dh=d->GetDepthStencilSurface(depth.out());
    if(dh==D3DERR_NOTFOUND){r.hr=S_FALSE;r.stage="live_capture_no_current_depth";return r;}
    if(!check(dh,"live_capture_get_depth"))return r;
    if(!depth.p||!targets[0].p||depth.p!=expectedDepth||targets[0].p!=expectedTarget){r.hr=S_FALSE;r.stage="live_capture_missing_current_surface";return r;}
    if(!check(targets[0].p->GetDesc(&td),"live_capture_target_desc")||!check(depth.p->GetDesc(&dd),"live_capture_depth_desc")||
       !check(d->GetViewport(&viewport),"live_capture_viewport")||!check(d->GetScissorRect(&scissor),"live_capture_scissor"))return r;
    if(!td.Width||!td.Height||
       td.Width!=dd.Width||td.Height!=dd.Height||td.MultiSampleType!=dd.MultiSampleType||td.MultiSampleQuality!=dd.MultiSampleQuality||
       td.MultiSampleType!=D3DMULTISAMPLE_NONE){
        r.hr=S_FALSE;r.stage="live_capture_current_depth_contract_unavailable";return r;
    }
    // Compatibility is constant for this device generation and depth
    // format. Keep the live surface/viewport checks above on every draw.
    if(!model||ctx.matchedDevice!=d||ctx.matchedDepth!=dd.Format){
        Ref<IDirect3D9> api;D3DDEVICE_CREATION_PARAMETERS creation{};D3DDISPLAYMODE display{};
        if(!check(d->GetDirect3D(api.out()),"live_capture_get_api")||!api.p||
           !check(d->GetCreationParameters(&creation),"live_capture_creation")||!check(d->GetDisplayMode(0,&display),"live_capture_display_mode"))return r;
        const HRESULT match=api.p->CheckDepthStencilMatch(creation.AdapterOrdinal,creation.DeviceType,display.Format,D3DFMT_A8R8G8B8,dd.Format);
        if(match==D3DERR_NOTAVAILABLE){r.hr=S_FALSE;r.stage="live_capture_native_depth_format_mismatch";return r;}
        if(!check(match,"live_capture_depth_format_check"))return r;
    }
    if(!check(prepare(d,ctx,td),"live_capture_create_matched_target"))return r;
    if(model){ctx.matchedDevice=d;ctx.matchedDepth=dd.Format;}
    if(!ctx.pixel.p&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(CoverageIDPS),ctx.pixel.out()),"live_capture_create_id_ps"))return r;
    IDirect3DPixelShader9* idShader=ctx.pixel.p;
    DWORD scissorEnabled=FALSE;
    Ref<IDirect3DVertexDeclaration9> declaration;
    float c0[4]{};
    if(!check(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissorEnabled),"capture_scissor")||
       (bounds&&(!check(d->GetVertexDeclaration(declaration.out()),"sheet_decl")||
                 !check(d->GetPixelShaderConstantF(0,c0,1),"sheet_c0")))||
       !check(d->CreateStateBlock(D3DSBT_ALL,state.out()),"live_capture_stateblock"))return r;
    // Do NOT call SetDepthStencilSurface, even to restore the same pointer:
    // DISCARD=TRUE native depth can become invalid when switched away.
    bool ready=true;for(UINT i=1;i<slots&&ready;++i)ready=check(d->SetRenderTarget(i,nullptr),"live_capture_detach_mrt");
    ready=ready&&check(d->SetRenderTarget(0,ctx.target.p),"live_capture_set_target");
    if(ready&&fail==FailPoint::after_target){ready=false;r.hr=E_FAIL;r.stage="live_capture_injected_after_target";}
    if(ready&&(!model||model->hintChannel<=1)){D3DVIEWPORT9 full{0,0,ctx.width,ctx.height,0,1};
        ready=check(d->SetViewport(&full),"live_capture_clear_viewport")&&check(d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE),"live_capture_clear_scissor")&&
            check(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0),"live_capture_clear_color_only")&&
            check(d->SetRenderState(D3DRS_SCISSORTESTENABLE,scissorEnabled),"live_capture_draw_scissor_enable")&&check(d->SetViewport(&viewport),"live_capture_draw_viewport")&&check(d->SetScissorRect(&scissor),"live_capture_draw_scissor");}
    const float color[4]{float(id)/255.f,0,0,1};
    ready=ready&&check(d->SetPixelShader(idShader),"live_capture_id_ps")&&check(d->SetPixelShaderConstantF(idConstant,color,1),"live_capture_id")&&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE,15),"live_capture_color_write")&&check(d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE),"live_capture_srgb")&&
        check(d->SetRenderState(D3DRS_DITHERENABLE,FALSE),"live_capture_dither")&&check(d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE),"live_capture_alpha_test")&&
        check(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE),"live_capture_alpha_blend")&&check(d->SetRenderState(D3DRS_FOGENABLE,FALSE),"live_capture_fog")&&
        check(d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE),"live_capture_no_z_write")&&check(d->SetRenderState(D3DRS_STENCILWRITEMASK,0),"live_capture_no_stencil_write");
    // Capture the projected glass without punching holes for foreground geometry.
    if(ready)ready=check(d->SetRenderState(D3DRS_ZENABLE,FALSE),"live_capture_raw_no_z_test")&&
        check(d->SetRenderState(D3DRS_STENCILENABLE,FALSE),"live_capture_raw_no_stencil_test");
    for(auto rs:{D3DRS_STENCILFAIL,D3DRS_STENCILZFAIL,D3DRS_STENCILPASS,D3DRS_CCW_STENCILFAIL,D3DRS_CCW_STENCILZFAIL,D3DRS_CCW_STENCILPASS})
        if(ready)ready=check(d->SetRenderState(rs,D3DSTENCILOP_KEEP),"live_capture_stencil_keep");
    // Current viewport/scissor, VS/constants/declaration/streams/cull stay native.
    if(ready&&model&&model->hintChannel){
        const float white[]={1,1,1,1};
        ready=check(d->SetPixelShaderConstantF(idConstant,white,1),"support_coverage")&&
              check(d->SetRenderState(D3DRS_COLORWRITEENABLE,model->hintChannel),"support_channel");
    }
    if(ready&&model&&model->isolatedSheet)
        ready=check(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"isolated_sheet_winding");
    if(ready&&model&&model->eye)ready=check(d->SetIndices(model->eye),"model_eye_indices");
    if(ready&&fail==FailPoint::before_draw){ready=false;r.hr=E_FAIL;r.stage="live_capture_injected_before_draw";}
    if(ready&&model&&model->lanes){
        UINT first=0;
        const float white[]={1,1,1,1};
        ready=check(d->SetPixelShaderConstantF(idConstant,white,1),"component_id");
        for(UINT i=0;ready&&i<model->lanes;++i){
            ready=check(d->SetRenderState(D3DRS_COLORWRITEENABLE,1u<<i),"component_channel")&&
                check(d->DrawIndexedPrimitive(args.type,args.base,args.minimum,args.vertices,first,model->counts[i]),"component_sheet");
            first+=3*model->counts[i];
        }
        r.captured=ready;
        if(ready){r.stage="component_capture";r.hr=S_OK;}
    }else if(ready){r.captured=check(d->DrawIndexedPrimitive(args.type,args.base,args.minimum,args.vertices,args.first,args.primitives),"live_capture_draw");
        if(r.captured){r.stage="live_capture_captured";if(fail==FailPoint::after_draw){r.hr=E_FAIL;r.stage="live_capture_injected_after_draw";}}}
    if(bounds&&r.captured&&r.hr==S_OK){
        const auto box=live_mask_bounds::evaluate(d,*bounds,ctx.texture.p,ctx.width,ctx.height,0,0,false,nullptr,true);
        if(!box.eligible){r.captured=false;r.hr=box.hr;r.stage=box.stage;}
    }
    HRESULT restored=S_OK;auto restore=[&](HRESULT h){if(FAILED(h)&&SUCCEEDED(restored))restored=h;};
    for(UINT i=1;i<slots;++i)restore(d->SetRenderTarget(i,nullptr));
    restore(d->SetRenderTarget(0,targets[0].p));for(UINT i=1;i<slots;++i)restore(d->SetRenderTarget(i,targets[i].p));
    restore(state.p->Apply());
    if(bounds){
        if(!declaration.p)restore(d->SetVertexDeclaration(nullptr));
        restore(d->SetPixelShaderConstantF(0,c0,1));
        restore(d->SetRenderState(D3DRS_SCISSORTESTENABLE,scissorEnabled));
    }
    if(original.p)restore(d->SetIndices(original.p));restore(d->SetViewport(&viewport));restore(d->SetScissorRect(&scissor));

    r.restored=SUCCEEDED(restored);if(!r.restored){r.hr=restored;r.stage="live_capture_restore_failed";}return r;
}
// General-component fallback only, never invoked by the steady follow path.
inline Result readback(IDirect3DDevice9* d,Context& ctx,Image& image){
    coverage::Context borrowed;
    borrowed.width=ctx.width;borrowed.height=ctx.height;borrowed.frameCleared=true;borrowed.lastID=1;
    borrowed.surface.p=ctx.target.p;if(borrowed.surface.p)borrowed.surface.p->AddRef();
    return coverage::readback(d,borrowed,image);
}
}
