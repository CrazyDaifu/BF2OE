#include "gpu_mask_zoom_seed_shader.hpp"
#include "gpu_mask_zoom_seed_shader_raw.hpp"
#include "gpu_mask_zoom_live_shader_raw.hpp"
#include "gpu_mask_zoom_transition_shader_raw.hpp"
#include "gpu_mask_zoom_shader_raw.hpp"
#include "gpu_mask_zoom_recovery_shader.hpp"
#include "seed_recovery_domain.hpp"
#pragma once
#include "gpu_mask_zoom_transition_shader.hpp"
#include "gpu_mask_zoom_live_shader.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include "gpu_summary.hpp"
#include "gpu_surface_budget.hpp"
#include "gpu_mask_zoom_shader.hpp"
#include "display_mask_resolution.hpp"
#include "radial_transition_geometry.hpp"
#include "lens_thermal_style.hpp"


// Internal GPU-mask backend. Public callers enter through masked_zoom::render_gpu
// with a current gpu_summary::View. This kernel does not admit a material.
namespace bf2oe_gpu_zoom {
template<class T> struct Ref {
    T* p = nullptr;
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    ~Ref() { reset(); }
    void reset() { if (p) { T* old = p; p = nullptr; old->Release(); } }
    T** out() { reset(); return &p; }
};
struct MaskView {
    UINT width = 0, height = 0;
    IDirect3DTexture9* texture = nullptr;
    const uint8_t* pixels = nullptr; // Exactly 0/1, row-major, no stride.
    size_t bytes = 0;
    UINT displayDivisor = 1;
};
struct Domain {
    IDirect3DSurface9* target = nullptr;
    IDirect3DSurface9* depth = nullptr;
    D3DVIEWPORT9 viewport{};
    bool preserveDepthBinding = false;
};
// All spatial transitions use the same c6 contract, independent of how
// the mask was acquired. An inset already covers part of the rim. Convert
// the remaining distance from original radius to displayed radius.
inline void transition_control(float* c6,unsigned percent,float scalePercent){
    const float width=percent*.01f;
    const float inset=(std::min)(.5f,(std::max)(0.f,-scalePercent*.01f));
    // Preserve the original default guard at every nonzero transition width.
    const float reserve=percent?.125f:0.f;
    c6[0]=width;
    const float inv=inset>0.f?1.f/(1.f-inset):1.f;
    c6[1]=(std::max)(0.f,reserve-inset)*inv;
    // Large optics can project past both the glass bevel and the inner rim.
    // Deduct explicit inset from both endpoints before GPU interpolation.
    c6[2]=(std::max)(0.f,(percent?.20f:0.f)-inset)*inv;
    c6[3]=0.f;
}
struct Settings {
    float centerX = 0, centerY = 0; // Pixel-index coordinates; pixel 0 is centered at UV .5/size.
    float bounds[4]{}; float scalePercent=0; float clip[4]{};
    float ratio = 1.5f; // Continuous paired camera ticket 1.0..4.0; UI permission remains 1.1..4.0.
    float opacity=1.f,featherPixels=0.f; // Outer kernel resolves auto radius; inward-only FINAL-mask feather.
    bf2oe_radial::Shape radial; unsigned spatialPercent=0;bool preScaled=false;
    float transitionBounds[4]{}; // Conservative final output pixel-index bbox; no weight texture.
    IDirect3DTexture9* liveBounds=nullptr;float liveFeatherRequest=-1.f;bool seedRows=false;
    IDirect3DTexture9* recoveryMask=nullptr;
    IDirect3DTexture9* recoveryBounds=nullptr;
    unsigned maximumExtentPercent=80;
    bool thermal=false,enemyHighlight=false;
    std::uint32_t enemyColor=0;
    IDirect3DTexture9* worldScene=nullptr; // Current Combined magnifier world color, or the normal snapshot.
    IDirect3DTexture9* heat=nullptr; // Borrowed same-frame world heat in target pixel coordinates.
    bf2oe_lens_thermal::Style thermalStyle;
};
struct Result {
    bool drawn = false, restored = true;
    HRESULT hr = S_OK;
    const char* stage = "not_started";
    const char* maskPath=nullptr;
    float edgeReserve=0.f,largeReserve=0.f; // c6.yz before per-ray interpolation.
};
enum class FailPoint { none, after_snapshot, before_draw, after_draw };
struct Context {
    Ref<IDirect3DTexture9> scene, mask;
    Ref<IDirect3DSurface9> sceneSurface,maskSurface;
    // One spare for switching between full glass and 1xH depth runs.
    Ref<IDirect3DTexture9> spare;
    Ref<IDirect3DSurface9> spareSurface;
    struct Programs {
        Ref<IDirect3DPixelShader9> pixel,transitionPixel,livePixel,seedPixel;
        bool transitionShaderFailed=false;
        void reset(){pixel.reset();transitionPixel.reset();livePixel.reset();seedPixel.reset();transitionShaderFailed=false;}
    } scaled,raw;
    Ref<IDirect3DPixelShader9> recoveryPixel;
    UINT width = 0, height = 0; // Scene/output dimensions remain full resolution.
    UINT maskDivisor = 1;
    UINT maskWidth = 0, maskHeight = 0; // Private replay-mask dimensions.
    D3DFORMAT format = D3DFMT_UNKNOWN, maskFormat = D3DFMT_UNKNOWN;
    uint64_t snapshotSerial = 0;
    bool replayReady = false;
    void reset_default() {
        spareSurface.reset();spare.reset();
        sceneSurface.reset(); maskSurface.reset(); scene.reset(); mask.reset();
        width = height = maskWidth = maskHeight = 0; maskDivisor=1; format = maskFormat = D3DFMT_UNKNOWN;
        ++snapshotSerial;replayReady=false;
    }
    void reset_all() { reset_default(); scaled.reset();raw.reset();recoveryPixel.reset(); }
    template<class Check>
    bool prepare_surfaces(IDirect3DDevice9* d,const D3DSURFACE_DESC& desc,
                          const D3DSURFACE_DESC& maskDesc,UINT divisor,Check check){
        if (width != desc.Width || height != desc.Height || format != desc.Format || maskDivisor!=divisor||
            maskWidth!=maskDesc.Width||maskHeight!=maskDesc.Height||maskFormat!=maskDesc.Format||!scene.p||!mask.p) {
            const auto standard=[](UINT w,UINT h,D3DFORMAT fmt,UINT div,UINT full,UINT rows){
                return div==1&&h==rows&&((fmt==D3DFMT_A32B32G32R32F&&w==1)||(fmt==D3DFMT_A8R8G8B8&&w==full));
            };
            const bool flip=width==desc.Width&&height==desc.Height&&format==desc.Format&&scene.p&&sceneSurface.p&&
                mask.p&&maskSurface.p&&maskFormat!=maskDesc.Format&&
                standard(maskWidth,maskHeight,maskFormat,maskDivisor,width,height)&&
                standard(maskDesc.Width,maskDesc.Height,maskDesc.Format,divisor,width,height);
            if(flip&&spare.p&&spareSurface.p){
                ++snapshotSerial;replayReady=false;
                std::swap(mask.p,spare.p);std::swap(maskSurface.p,spareSurface.p);
                maskWidth=maskDesc.Width;maskFormat=maskDesc.Format;return true;
            }
            D3DCAPS9 caps{};
            if(!d||!check(d->GetDeviceCaps(&caps),"gpu_surface_caps"))return false;
            using namespace bf2oe_gpu_surface;
            const bool color=desc.Format==D3DFMT_A8R8G8B8||desc.Format==D3DFMT_X8R8G8B8;
            const UINT maskBytes=maskDesc.Format==D3DFMT_A32B32G32R32F?16u:maskDesc.Format==D3DFMT_A8R8G8B8?4u:0u;
            if(!color||!allows(caps,desc.Width,desc.Height,4,0,ColorTargetBudget)||
               !allows(caps,maskDesc.Width,maskDesc.Height,maskBytes,0,ColorTargetBudget))
                return check(D3DERR_NOTAVAILABLE,"gpu_scene_or_mask_budget");
            // Row masks and native glass masks share a scene, never a replay ticket.
            if(width!=desc.Width||height!=desc.Height||format!=desc.Format||!scene.p||!sceneSurface.p){
                reset_default();
                if(!check(d->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,
                        desc.Format,D3DPOOL_DEFAULT,scene.out(),nullptr),"create_scene")||
                   !check(scene.p->GetSurfaceLevel(0,sceneSurface.out()),"scene_surface")){
                    reset_default();return false;
                }
            }else{
                ++snapshotSerial;replayReady=false;
                spareSurface.reset();spare.reset();
                if(flip){std::swap(mask.p,spare.p);std::swap(maskSurface.p,spareSurface.p);}
                else{maskSurface.reset();mask.reset();}
            }
            if (!check(d->CreateTexture(maskDesc.Width,maskDesc.Height,1,D3DUSAGE_RENDERTARGET,maskDesc.Format,D3DPOOL_DEFAULT,mask.out(),nullptr),"create_gpu_mask") ||
                !check(mask.p->GetSurfaceLevel(0,maskSurface.out()),"gpu_mask_surface")) {
                reset_default(); return false;
            }
            width = desc.Width; height = desc.Height; format = desc.Format;
            maskWidth=maskDesc.Width;maskHeight=maskDesc.Height;maskFormat=maskDesc.Format;maskDivisor=divisor;
        }
        return true;
    }
};
// One stack-owned token for this exact successful pre-native snapshot/mask.
// Real target/depth references survive the intervening original lens draw.
struct Replay {
    Ref<IDirect3DSurface9> target,depth;
    Ref<IDirect3DTexture9> heat,worldScene;
    Ref<IDirect3DTexture9> recoveryMask,recoveryBounds;
    const Context* owner=nullptr;
    uint64_t serial=0;
    D3DVIEWPORT9 viewport{};
    RECT scissor{};DWORD scissorEnabled=FALSE;
    Settings settings;
    bool preserveDepthBinding = false;
    void clear(){target.reset();depth.reset();heat.reset();worldScene.reset();recoveryMask.reset();recoveryBounds.reset();settings.worldScene=nullptr;settings.heat=nullptr;settings.recoveryMask=settings.recoveryBounds=nullptr;owner=nullptr;serial=0;}
};

inline bool same_viewport(const D3DVIEWPORT9& a, const D3DVIEWPORT9& b) {
    return a.X == b.X && a.Y == b.Y && a.Width == b.Width && a.Height == b.Height &&
           a.MinZ == b.MinZ && a.MaxZ == b.MaxZ;
}

inline bool heat_texture_ready(IDirect3DDevice9* d, IDirect3DTexture9* texture,
        IDirect3DSurface9* target,const D3DSURFACE_DESC& targetDesc) {
    if(!texture||texture->GetLevelCount()!=1)return false;
    D3DSURFACE_DESC desc{};
    if(FAILED(texture->GetLevelDesc(0,&desc))||
       (desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8))return false;
    // The heat producer can supply a private black 1x1 texture when only
    // the current lens aperture and scene color are known.
    if((desc.Width!=targetDesc.Width||desc.Height!=targetDesc.Height)&&
       (desc.Width!=1u||desc.Height!=1u))return false;
    Ref<IDirect3DDevice9> owner;
    Ref<IDirect3DSurface9> source;
    return SUCCEEDED(texture->GetDevice(owner.out()))&&owner.p==d&&
        SUCCEEDED(texture->GetSurfaceLevel(0,source.out()))&&source.p&&source.p!=target;
}

template<class Check> inline bool bind_heat_texture(IDirect3DDevice9* d,IDirect3DTexture9* heat,
        bf2oe_lens_thermal::Style style,bool enemyHighlight,std::uint32_t enemyColor,const Check& check){
    constexpr DWORD sampler=3;
    float parameters[]{float(style.palette),style.contrastPercent*.01f,
        style.strengthPercent*.01f,style.detailPercent*.01f};
    if(enemyHighlight){
        parameters[0]=float((enemyColor>>16)&255u)/255.f;
        parameters[1]=float((enemyColor>>8)&255u)/255.f;
        parameters[2]=float(enemyColor&255u)/255.f;
        parameters[3]=0;
    }
    return check(d->SetTexture(sampler,heat),"set_world_heat")&&
        check(d->SetPixelShaderConstantF(bf2oe_lens_thermal::ShaderConstant,parameters,1),"set_thermal_style")&&
        check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP),"heat_address_u")&&
        check(d->SetSamplerState(sampler,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP),"heat_address_v")&&
        check(d->SetSamplerState(sampler,D3DSAMP_MINFILTER,D3DTEXF_POINT),"heat_min_filter")&&
        check(d->SetSamplerState(sampler,D3DSAMP_MAGFILTER,D3DTEXF_POINT),"heat_mag_filter")&&
        check(d->SetSamplerState(sampler,D3DSAMP_MIPFILTER,D3DTEXF_NONE),"heat_mip_filter")&&
        check(d->SetSamplerState(sampler,D3DSAMP_SRGBTEXTURE,FALSE),"heat_linear_values");
}

inline Result render_impl(IDirect3DDevice9* d, Context& ctx, const MaskView& mask,
                     const Domain& domain, const Settings& settings,
                     FailPoint fail,const Replay* replay,Replay* prepared,bool copyColor=false) {
    Result result;
    const bool resize=!settings.preScaled&&settings.scalePercent!=0.f;
    auto& programs=resize?ctx.scaled:ctx.raw;
    const bool postProcessed=settings.thermal||settings.enemyHighlight;
    bool transitionActive=settings.spatialPercent>0&&settings.spatialPercent<=100;
    bool recover=settings.seedRows&&settings.recoveryMask&&settings.recoveryBounds;
    const UINT savedConstantCount=settings.liveBounds?9u:(transitionActive?8u:7u);
    bool transitionShaderFallback=false;
    auto check = [&](HRESULT h, const char* stage) {
        if (FAILED(h)) { result.hr = h; result.stage = stage; return false; }
        return true;
    };
    auto reject = [&](const char* stage) { result.hr = E_INVALIDARG; result.stage = stage; };
    const uint64_t count = uint64_t(mask.width) * mask.height;
    if (!d || !domain.target || !mask.texture || !mask.width || !mask.height ||
        mask.bytes != count) { reject("mask_input"); return result; }
    if(replay&&(replay->owner!=&ctx||replay->serial!=ctx.snapshotSerial||!ctx.scene.p||!ctx.mask.p)){
        reject("snapshot_ticket");return result;
    }
    if (!std::isfinite(settings.centerX) || !std::isfinite(settings.centerY) ||
        settings.centerX < 0 || settings.centerX >= mask.width ||
        settings.centerY < 0 || settings.centerY >= mask.height ||
        !std::isfinite(settings.ratio) ||
        settings.ratio < 1.f || settings.ratio > 4.f ||
        !std::isfinite(settings.opacity) || settings.opacity<0.f || settings.opacity>1.f ||
        !std::isfinite(settings.featherPixels) || settings.featherPixels<0.f || settings.featherPixels>12.f) { reject("settings"); return result; }
    Ref<IDirect3DSurface9> originalTargets[4], originalDepth;
    Ref<IDirect3DStateBlock9> state;
    D3DCAPS9 caps{}; D3DSURFACE_DESC desc{}; D3DVIEWPORT9 viewport{};
    RECT scissor{}; DWORD scissorEnabled = FALSE; float constants[36]{}, thermalConstant[4]{};
    if (!check(d->GetDeviceCaps(&caps), "get_caps")) return result;
    const UINT slots = caps.NumSimultaneousRTs < 4 ? caps.NumSimultaneousRTs : 4;
    if (!slots) { reject("target_slots"); return result; }
    for (UINT i = 0; i < slots; ++i) {
        HRESULT h = d->GetRenderTarget(i, originalTargets[i].out());
        if (i && h == D3DERR_NOTFOUND) continue;
        if (!check(h, "get_target")) return result;
    }
    const HRESULT dh = d->GetDepthStencilSurface(originalDepth.out());
    if (dh != D3DERR_NOTFOUND && !check(dh, "get_depth")) return result;
    if (!check(d->GetViewport(&viewport), "get_viewport")) return result;
    // Equal sizes never authorize crossing a render target, depth or view domain.
    if (originalTargets[0].p != domain.target ||
        (!copyColor&&(originalDepth.p != domain.depth || !same_viewport(viewport, domain.viewport)))) {
        reject("domain_changed"); return result;
    }
    if (!check(originalTargets[0].p->GetDesc(&desc), "target_desc") ||
        !check(d->GetScissorRect(&scissor), "get_scissor") ||
        !check(d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnabled), "get_scissor_enable") ||
        !check(d->GetPixelShaderConstantF(0, constants, savedConstantCount), "get_constant") ||
        (postProcessed&&!check(d->GetPixelShaderConstantF(
            bf2oe_lens_thermal::ShaderConstant,thermalConstant,1),"get_thermal_style"))) return result;
    if (desc.Width != mask.width || desc.Height != mask.height) { reject("target_dimensions"); return result; }
    if(replay&&!copyColor&&(scissorEnabled!=replay->scissorEnabled||(scissorEnabled&&memcmp(&scissor,&replay->scissor,sizeof(scissor))))){
        reject("snapshot_scissor_changed");return result;
    }
    if(prepared){prepared->scissor=scissor;prepared->scissorEnabled=scissorEnabled;}
    if (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8) {
        result.hr = D3DERR_NOTAVAILABLE; result.stage = "target_format"; return result;
    }
    if(postProcessed&&!heat_texture_ready(d,settings.heat,domain.target,desc)){
        reject("world_heat_texture_unavailable");return result;
    }
    // A display texture may be half- or quarter-sized; all coordinates/constants below
    // remain in the original target domain. Never resize the scene or native DS.
    D3DSURFACE_DESC maskDesc{};
    if(!check(mask.texture->GetLevelDesc(0,&maskDesc),"mask_texture_desc"))return result;
    if(!bf2oe_display_mask::valid_divisor(mask.displayDivisor)||maskDesc.Format!=(settings.seedRows?D3DFMT_A32B32G32R32F:D3DFMT_A8R8G8B8) ||
       maskDesc.Width!=(settings.seedRows?1u:bf2oe_display_mask::extent(mask.width,mask.displayDivisor))||
       maskDesc.Height!=bf2oe_display_mask::extent(mask.height,mask.displayDivisor)){
        reject("mask_texture_dimensions");return result;}
    if(!replay){
    if(!ctx.prepare_surfaces(d,desc,maskDesc,mask.displayDivisor,check))return result;
    if (ctx.sceneSurface.p == originalTargets[0].p) { reject("scene_alias"); return result; }
    Ref<IDirect3DSurface9> currentMask;
    if(!check(mask.texture->GetSurfaceLevel(0,currentMask.out()),"current_gpu_mask_surface"))return result;
    if(currentMask.p==ctx.maskSurface.p){reject("gpu_mask_alias");return result;}
    // Queue-order copy of THIS current capture, not a retained screen mask.
    // The private copy makes details-OFF replay independent of capture reuse.
    if(!check(d->StretchRect(currentMask.p,nullptr,ctx.maskSurface.p,nullptr,D3DTEXF_NONE),"snapshot_current_gpu_mask"))return result;
    if (!settings.worldScene&&!check(d->StretchRect(originalTargets[0].p, nullptr, ctx.sceneSurface.p, nullptr,
        D3DTEXF_NONE), "snapshot_scene")) return result;

    ++ctx.snapshotSerial;
    if (fail == FailPoint::after_snapshot) { result.hr = E_FAIL; result.stage = "injected_after_snapshot"; return result; }
    }else if(ctx.width!=desc.Width||ctx.height!=desc.Height||ctx.format!=desc.Format||ctx.maskDivisor!=mask.displayDivisor||ctx.maskWidth!=maskDesc.Width||ctx.maskHeight!=maskDesc.Height||ctx.maskFormat!=maskDesc.Format){
        reject("snapshot_domain_changed");return result;
    }
    // Create only the compositor consumed by this draw. Replay can switch
    // from scaled zoom to raw color restoration, so resolve it here too.
    if(settings.seedRows&&!settings.liveBounds){reject("seed_rows_need_current_bounds");return result;}
    if(settings.liveBounds){
        auto& program=settings.seedRows?programs.seedPixel:programs.livePixel;
        if(!program.p){
            const BYTE* code=settings.seedRows?(resize?GPUMaskZoomSeedPS:GPUMaskZoomSeedPSRaw):
                (resize?GPUMaskZoomLivePS:GPUMaskZoomLivePSRaw);
            if(!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(code),program.out()),
                      settings.seedRows?"create_seed_rows_ps":"create_live_bounds_ps"))return result;
        }
    }else{
        if(transitionActive&&(programs.transitionShaderFailed||(!programs.transitionPixel.p&&
           FAILED(d->CreatePixelShader(reinterpret_cast<const DWORD*>(resize?GPUMaskZoomTransitionPS:GPUMaskZoomTransitionPSRaw),
                                       programs.transitionPixel.out()))))){
            programs.transitionShaderFailed=true;transitionActive=false;transitionShaderFallback=true;
        }
        if(!transitionActive&&!programs.pixel.p&&!check(d->CreatePixelShader(
            reinterpret_cast<const DWORD*>(resize?GPUMaskZoomPS:GPUMaskZoomPSRaw),programs.pixel.out()),"create_ps"))return result;
    }
    if(recover&&!ctx.recoveryPixel.p&&FAILED(d->CreatePixelShader(
            reinterpret_cast<const DWORD*>(GPUMaskZoomRecoveryPS),ctx.recoveryPixel.out())))recover=false;
    if (!check(d->CreateStateBlock(D3DSBT_ALL, state.out()), "create_stateblock")) return result;
    // Legacy callers keep their previous binding path. The new observation
    // route uses a proven native device and must keep discardable DS bound
    // across the entire operation, including this depth-disabled screen pass.
    bool ready = domain.preserveDepthBinding||check(d->SetDepthStencilSurface(nullptr),"detach_source_depth");
    for (UINT i = 1; i < slots && ready; ++i) ready = check(d->SetRenderTarget(i, nullptr), "detach_mrt");
    const D3DVIEWPORT9 full{0, 0, mask.width, mask.height, 0.f, 1.f};
    const float factor=resize?1.f+settings.scalePercent*.01f:1.f;
    const bool radialActive=settings.spatialPercent>0&&settings.spatialPercent<=100&&settings.scalePercent==0.f&&bf2oe_radial::within(settings.radial,settings.centerX,settings.centerY,settings.clip[0],settings.clip[1],settings.clip[2],settings.clip[3]);
    const float thermalMode=settings.enemyHighlight?2.f:settings.thermal?1.f:0.f;
    float value[28]{(settings.centerX+.5f)/mask.width,(settings.centerY+.5f)/mask.height,
        1.f/settings.ratio,thermalMode,
        (settings.bounds[0]+settings.bounds[2])*.5f/mask.width,(settings.bounds[1]+settings.bounds[3])*.5f/mask.height,resize?1.f/factor:1.f,0,
        settings.bounds[0]/mask.width,settings.bounds[1]/mask.height,settings.bounds[2]/mask.width,settings.bounds[3]/mask.height,
        settings.clip[0]/mask.width,settings.clip[1]/mask.height,settings.clip[2]/mask.width,settings.clip[3]/mask.height,
        float(mask.width),float(mask.height),(settings.bounds[0]+settings.bounds[2])*.5f,(settings.bounds[1]+settings.bounds[3])*.5f,
        settings.featherPixels,settings.opacity,0,0,
        radialActive?1.f/settings.radial.radiusX:0.f,radialActive?1.f/settings.radial.radiusY:0.f,
        radialActive?settings.spatialPercent*.01f:0.f,radialActive?1.f:0.f};
    if(transitionActive||settings.liveBounds)
        transition_control(value+24,transitionActive?settings.spatialPercent:0u,settings.scalePercent);
    if(settings.liveBounds){
        // c2 is unused by both live kernels' mask mapping. Supply the exact
        // native viewport to the unscaled bbox limit, not optical-center or
        // scissor-derived coordinates. Existing c0..c8 save/restore covers it.
        value[8]=float(domain.viewport.X);value[9]=float(domain.viewport.Y);
        value[10]=float(uint64_t(domain.viewport.X)+domain.viewport.Width);
        value[11]=float(uint64_t(domain.viewport.Y)+domain.viewport.Height);
    }
    ready = ready && check(d->SetViewport(&full), "set_viewport") &&
        check(d->SetVertexShader(nullptr), "set_vs") &&
        check(d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1), "set_fvf") &&
        check(d->SetStreamSourceFreq(0, 1), "set_stream_frequency") &&
        check(d->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0), "set_texcoord") &&
        check(d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE), "set_texcoord_transform") &&
        check(d->SetPixelShader(settings.seedRows?programs.seedPixel.p:settings.liveBounds?programs.livePixel.p:(transitionActive?programs.transitionPixel.p:programs.pixel.p)), "set_ps") &&
        check(d->SetPixelShaderConstantF(0, value, 7), "set_center_ratio") &&
        check(d->SetTexture(0, settings.worldScene?settings.worldScene:ctx.scene.p), "set_scene") &&
        check(d->SetTexture(1, ctx.mask.p), "set_mask");
    if(ready&&postProcessed)ready=bind_heat_texture(d,settings.heat,settings.thermalStyle,
        settings.enemyHighlight,settings.enemyColor,check);
    if(ready&&transitionActive&&!settings.liveBounds)
        ready=check(d->SetPixelShaderConstantF(7,settings.transitionBounds,1),"set_gpu_radial_bounds");
    if(ready&&settings.liveBounds){
        const unsigned maximumExtent=settings.maximumExtentPercent>=1&&settings.maximumExtentPercent<=85?settings.maximumExtentPercent:80;
        const float liveControl[4]{settings.liveFeatherRequest,float(maximumExtent),0.f,0.f};
        ready=check(d->SetTexture(2,settings.liveBounds),"set_current_gpu_bounds")&&
            check(d->SetPixelShaderConstantF(8,liveControl,1),"set_live_feather_request");
    }
    // Scene, lens mask and optional live bounds do not use the heat sampler.
    for (UINT i = 0; i < (settings.liveBounds?3u:2u) && ready; ++i) {
        ready = check(d->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP), "sampler_u") &&
            check(d->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP), "sampler_v") &&
            check(d->SetSamplerState(i, D3DSAMP_MINFILTER, i||copyColor ? D3DTEXF_POINT : D3DTEXF_LINEAR), "sampler_min") &&
            check(d->SetSamplerState(i, D3DSAMP_MAGFILTER, i||copyColor ? D3DTEXF_POINT : D3DTEXF_LINEAR), "sampler_mag") &&
            check(d->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE), "sampler_mip") &&
            check(d->SetSamplerState(i, D3DSAMP_SRGBTEXTURE, FALSE), "sampler_srgb");
    }
    ready = ready && check(d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE), "scissor") &&
        check(d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE), "cull") &&
        check(d->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID), "fill") &&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE, 15), "color_write") &&
        check(d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE), "srgb_write") &&
        check(d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE), "alpha_test") &&
        check(d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE), "blend") &&
        check(d->SetRenderState(D3DRS_FOGENABLE, FALSE), "fog") &&
        check(d->SetRenderState(D3DRS_STENCILENABLE, FALSE), "stencil") &&
        check(d->SetRenderState(D3DRS_ZENABLE, FALSE), "z") &&
        check(d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE), "z_write") &&
        check(d->SetRenderState(D3DRS_DITHERENABLE, FALSE), "dither") &&
        check(d->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xffffffffu), "multisample_mask") &&
        check(d->SetRenderState(D3DRS_CLIPPLANEENABLE, 0), "clip_planes");
    if (ready && fail == FailPoint::before_draw) { ready = false; result.hr = E_FAIL; result.stage = "injected_before_draw"; }
    struct Vertex { float x, y, z, rhw, u, v; };
    const float w = float(mask.width) - .5f, h = float(mask.height) - .5f;
    const Vertex quad[4]{{-.5f, -.5f, 0, 1, 0, 0}, {w, -.5f, 0, 1, 1, 0},
        {-.5f, h, 0, 1, 0, 1}, {w, h, 0, 1, 1, 1}};
    if (ready) {
        result.drawn = check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex)), "composite_draw");
        if(result.drawn){
            result.maskPath=settings.seedRows?"rows":settings.liveBounds?"live":settings.preScaled?"pre_scaled":"texture";
            if(transitionActive){result.edgeReserve=value[25];result.largeReserve=value[26];}
        }
        if (result.drawn) result.stage = transitionShaderFallback?"drawn_transition_shader_fallback":"drawn";
        // A successful primary seed proof leaves these recovery bounds empty.
        // No readback, and replay uses the same current pixels and proof.
        if(result.drawn&&recover&&
           SUCCEEDED(d->SetPixelShader(ctx.recoveryPixel.p))&&
           SUCCEEDED(d->SetTexture(1,settings.recoveryMask))&&
           SUCCEEDED(d->SetTexture(2,settings.recoveryBounds))){
            const float reach=bf2oe_seed_recovery::HalfSpan+1.f;
            const float x=float(domain.viewport.X+domain.viewport.Width/2);
            const float y=float(domain.viewport.Y+domain.viewport.Height/2);
            const float left=(std::max)(0.f,std::floor(x-reach)),top=(std::max)(0.f,std::floor(y-reach));
            const float right=(std::min)(float(mask.width),std::ceil(x+reach));
            const float bottom=(std::min)(float(mask.height),std::ceil(y+reach));
            const Vertex recoveryQuad[]{
                {left-.5f,top-.5f,0,1,left/mask.width,top/mask.height},
                {right-.5f,top-.5f,0,1,right/mask.width,top/mask.height},
                {left-.5f,bottom-.5f,0,1,left/mask.width,bottom/mask.height},
                {right-.5f,bottom-.5f,0,1,right/mask.width,bottom/mask.height}};
            d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,recoveryQuad,sizeof(Vertex));
        }
        if (result.drawn && fail == FailPoint::after_draw) { result.hr = E_FAIL; result.stage = "injected_after_draw"; }
    }
    HRESULT restoration = S_OK;
    auto restore = [&](HRESULT h) { if (FAILED(h) && SUCCEEDED(restoration)) restoration = h; };
    if(!domain.preserveDepthBinding)restore(d->SetDepthStencilSurface(nullptr));
    for (UINT i = 1; i < slots; ++i) restore(d->SetRenderTarget(i, nullptr));
    restore(d->SetRenderTarget(0, originalTargets[0].p));
    for (UINT i = 1; i < slots; ++i) restore(d->SetRenderTarget(i, originalTargets[i].p));
    if(!domain.preserveDepthBinding)restore(d->SetDepthStencilSurface(originalDepth.p));
    restore(state.p->Apply());
    restore(d->SetPixelShaderConstantF(0, constants, savedConstantCount));
    if(postProcessed)restore(d->SetPixelShaderConstantF(
        bf2oe_lens_thermal::ShaderConstant,thermalConstant,1));
    restore(d->SetViewport(&viewport));
    restore(d->SetScissorRect(&scissor));
    restore(d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnabled));

    result.restored = SUCCEEDED(restoration);
    if (!result.restored) { result.hr = restoration; result.stage = "restore_failed"; }
    return result;
}
inline Result render(IDirect3DDevice9* d,Context& ctx,const MaskView& mask,
        const Domain& domain,const Settings& settings,FailPoint fail=FailPoint::none,Replay* prepared=nullptr){
    if(prepared)prepared->clear();ctx.replayReady=false;
    const auto result=render_impl(d,ctx,mask,domain,settings,fail,nullptr,prepared);
    if(prepared&&result.drawn&&result.restored&&SUCCEEDED(result.hr)){
        prepared->target.p=domain.target;domain.target->AddRef();
        if(domain.depth){prepared->depth.p=domain.depth;domain.depth->AddRef();}
        if(settings.worldScene){prepared->worldScene.p=settings.worldScene;settings.worldScene->AddRef();}
        if(settings.thermal||settings.enemyHighlight){prepared->heat.p=settings.heat;settings.heat->AddRef();}
        if(settings.recoveryMask){prepared->recoveryMask.p=settings.recoveryMask;settings.recoveryMask->AddRef();}
        if(settings.recoveryBounds){prepared->recoveryBounds.p=settings.recoveryBounds;settings.recoveryBounds->AddRef();}
        prepared->owner=&ctx;prepared->serial=ctx.snapshotSerial;prepared->viewport=domain.viewport;prepared->settings=settings;
        prepared->preserveDepthBinding=domain.preserveDepthBinding;
        ctx.replayReady=true;
    }
    return result;
}
inline Result redraw(IDirect3DDevice9* d,Context& ctx,const Replay& prepared){
    if(!ctx.replayReady||prepared.owner!=&ctx||prepared.serial!=ctx.snapshotSerial||!prepared.target.p){
        Result rejected;rejected.hr=E_INVALIDARG;rejected.stage="snapshot_ticket";return rejected;
    }
    ctx.replayReady=false; // Exactly once; never adopt another draw's snapshot.
    const MaskView mask{ctx.width,ctx.height,ctx.mask.p,nullptr,size_t(ctx.width)*ctx.height,ctx.maskDivisor};
    return render_impl(d,ctx,mask,{prepared.target.p,prepared.depth.p,prepared.viewport,prepared.preserveDepthBinding},prepared.settings,FailPoint::none,&prepared,nullptr);
}
inline Result restore_lens_color(IDirect3DDevice9* d,Context& ctx,const Replay& prepared,IDirect3DTexture9* color,
        IDirect3DSurface9* provenOutput=nullptr){
    auto settings=prepared.settings;
    settings.worldScene=color;settings.thermal=settings.enemyHighlight=false;settings.heat=nullptr;
    settings.ratio=1.f;settings.scalePercent=0.f;settings.featherPixels=0.f;settings.liveFeatherRequest=0.f;settings.spatialPercent=0;
    const MaskView mask{ctx.width,ctx.height,ctx.mask.p,nullptr,size_t(ctx.width)*ctx.height,ctx.maskDivisor};
    return render_impl(d,ctx,mask,{provenOutput?provenOutput:prepared.target.p,nullptr,prepared.viewport,true},settings,
        FailPoint::none,&prepared,nullptr,true);
}
} // namespace bf2oe_gpu_zoom
