#pragma once
#include "masked_zoom_transition_shader.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include "masked_zoom_shader.hpp"
#include "gpu_mask_composite.hpp"
#include "gpu_surface_budget.hpp"
#include "display_mask_resolution.hpp"
#include "display_mask_upload.hpp"
#include "radial_transition_geometry.hpp"

// Screen composite only. The caller must supply one already-selected, closed,
// four-connected exact-ID component; this kernel does not infer lens semantics.
namespace masked_zoom {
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
    const uint8_t* pixels = nullptr; // Exactly 0/1, row-major, no stride.
    size_t bytes = 0;
};
struct Domain {
    IDirect3DSurface9* target = nullptr;
    IDirect3DSurface9* depth = nullptr;
    D3DVIEWPORT9 viewport{};
    bool preserveDepthBinding = false;
};
struct Settings {
    float centerX = 0, centerY = 0; // Pixel-index coordinates; pixel 0 is centered at UV .5/size.
    float ratio = 1.5f; // Continuous paired camera ticket 1.0..4.0; UI permission remains 1.1..4.0.
    float opacity = 1.f; // Mix ordinary and magnified samples of the SAME snapshot; 0 still draws identity.
    float featherPixels = -1.f; // -1: 5% of mask short side, rounded/clamped 4..12; 0: hard edge; explicit 0..12.
    bf2oe_radial::Shape radial; unsigned spatialPercent=0;
    float transitionBounds[4]{}; // Conservative final output pixel-index bbox; no weight texture.
    unsigned maximumExtentPercent=80;
    IDirect3DTexture9* liveBounds=nullptr;bool seedRows=false; // Borrowed current GPU bbox; draw/replay scoped.
    IDirect3DTexture9* recoveryMask=nullptr;
    IDirect3DTexture9* recoveryBounds=nullptr;
    bool thermal=false,enemyHighlight=false;
    std::uint32_t enemyColor=0;
    IDirect3DTexture9* worldScene=nullptr; // Current Combined magnifier world color, or the normal snapshot.
    IDirect3DTexture9* heat=nullptr; // Borrowed same-frame world heat in target pixel coordinates.
    bf2oe_lens_thermal::Style thermalStyle;
    int fallbackScale=0;
    bf2oe_region::Bounds fallbackBounds{};
};
inline float resolve_feather_pixels(float requested,float shortSide) {
    if(requested!=-1.f)return requested;
    return (std::max)(4.f,(std::min)(12.f,std::floor(shortSide*.05f+.5f)));
}
using Result=bf2oe_gpu_zoom::Result;
enum class FailPoint { none, after_snapshot, before_draw, after_draw };
struct Context {
    bf2oe_gpu_zoom::Context gpu;
    Ref<IDirect3DTexture9> scene, mask, fullScreenMask;
    Ref<IDirect3DSurface9> sceneSurface;
    Ref<IDirect3DPixelShader9> pixel,transitionPixel;
    bool transitionShaderFailed=false;
    UINT width = 0, height = 0;
    UINT fullScreenWidth = 0, fullScreenHeight = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN;
    uint64_t snapshotSerial = 0;
    bool replayReady = false;
    float activeFeatherPixels = 0.f;
    void reset_default() {
        gpu.reset_default();
        sceneSurface.reset(); scene.reset(); mask.reset();
        fullScreenMask.reset(); fullScreenWidth = fullScreenHeight = 0;
        width = height = 0; format = D3DFMT_UNKNOWN;
        ++snapshotSerial;replayReady=false;activeFeatherPixels=0.f;
    }
    void reset_all() { reset_default(); gpu.reset_all(); pixel.reset();transitionPixel.reset();transitionShaderFailed=false; }
};
// One stack-owned token for this exact successful pre-native snapshot/mask.
// Real target/depth references survive the intervening original lens draw.
struct Replay {
    bf2oe_gpu_zoom::Replay gpu;
    bool gpuActive=false;
    Ref<IDirect3DSurface9> target,depth;
    Ref<IDirect3DTexture9> heat,worldScene;
    const Context* owner=nullptr;
    uint64_t serial=0;
    D3DVIEWPORT9 viewport{};
    RECT scissor{};DWORD scissorEnabled=FALSE;
    Settings settings;
    bool preserveDepthBinding = false;
    void clear(){gpu.clear();gpuActive=false;target.reset();depth.reset();heat.reset();worldScene.reset();settings.worldScene=nullptr;settings.heat=nullptr;owner=nullptr;serial=0;}
};

inline bool same_viewport(const D3DVIEWPORT9& a, const D3DVIEWPORT9& b) {
    return a.X == b.X && a.Y == b.Y && a.Width == b.Width && a.Height == b.Height &&
           a.MinZ == b.MinZ && a.MaxZ == b.MaxZ;
}

// The caller owns scene boundaries. No BeginScene, EndScene or readback is issued.
inline Result render_impl(IDirect3DDevice9* d, Context& ctx, const MaskView& mask,
                     const Domain& domain, const Settings& settings,
                     FailPoint fail,const Replay* replay,Replay* prepared,bool copyColor=false) {
    Result result;
    const bool postProcessed=settings.thermal||settings.enemyHighlight;
    const bool resize=settings.fallbackScale!=0;
    auto& scaled=ctx.gpu.scaled;
    bool transitionActive=settings.spatialPercent>0&&settings.spatialPercent<=100;
    const UINT savedConstantCount=transitionActive?8u:7u;
    bool transitionShaderFallback=false;
    auto check = [&](HRESULT h, const char* stage) {
        if (FAILED(h)) { result.hr = h; result.stage = stage; return false; }
        return true;
    };
    auto reject = [&](const char* stage) { result.hr = E_INVALIDARG; result.stage = stage; };
    const uint64_t count = uint64_t(mask.width) * mask.height;
    if (!d || !domain.target || (!replay&&!mask.pixels) || !mask.width || !mask.height ||
        count > 4194304u || mask.bytes != count) { reject("mask_input"); return result; }
    if(replay&&(replay->owner!=&ctx||replay->serial!=ctx.snapshotSerial||!ctx.scene.p||!ctx.mask.p)){
        reject("snapshot_ticket");return result;
    }
    if (!std::isfinite(settings.centerX) || !std::isfinite(settings.centerY) ||
        settings.centerX < 0 || settings.centerX >= mask.width ||
        settings.centerY < 0 || settings.centerY >= mask.height ||
        !std::isfinite(settings.ratio) ||
        settings.ratio < 1.f || settings.ratio > 4.f ||
        !std::isfinite(settings.opacity) || settings.opacity < 0.f || settings.opacity > 1.f ||
        !std::isfinite(settings.featherPixels) ||
        (settings.featherPixels != -1.f && (settings.featherPixels < 0.f || settings.featherPixels > 12.f))) { reject("settings"); return result; }
    Ref<IDirect3DSurface9> originalTargets[4], originalDepth;
    Ref<IDirect3DStateBlock9> state;
    D3DCAPS9 caps{}; D3DSURFACE_DESC desc{}; D3DVIEWPORT9 viewport{};
    RECT scissor{}; DWORD scissorEnabled = FALSE; float constants[32]{}, thermalConstant[4]{};
    float resolvedFeather=settings.featherPixels;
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
        (!copyColor&&(originalDepth.p != domain.depth || !same_viewport(viewport,domain.viewport)))) {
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
    if(postProcessed&&!bf2oe_gpu_zoom::heat_texture_ready(d,settings.heat,domain.target,desc)){
        reject("world_heat_texture_unavailable");return result;
    }
    if(!replay){
    size_t selected = 0; UINT x0=mask.width,y0=mask.height,x1=0,y1=0;
    for (UINT y = 0; y < mask.height; ++y) for (UINT x = 0; x < mask.width; ++x) {
        const uint8_t v = mask.pixels[size_t(y) * mask.width + x];
        if (v > 1) { reject("mask_not_binary"); return result; }
        if (!v) continue;
        ++selected;x0=(std::min)(x0,x);y0=(std::min)(y0,y);x1=(std::max)(x1,x+1);y1=(std::max)(y1,y+1);
        if (x < viewport.X || x >= uint64_t(viewport.X) + viewport.Width ||
            y < viewport.Y || y >= uint64_t(viewport.Y) + viewport.Height ||
            (scissorEnabled && (int64_t(x) < scissor.left || int64_t(x) >= scissor.right ||
                               int64_t(y) < scissor.top || int64_t(y) >= scissor.bottom))) {
            reject("mask_outside_source_domain"); return result;
        }
    }
    if (!selected) { reject("mask_empty"); return result; }
    resolvedFeather=resolve_feather_pixels(settings.featherPixels,float((std::min)(x1-x0,y1-y0)));
    if (ctx.width != desc.Width || ctx.height != desc.Height || ctx.format != desc.Format || !ctx.scene.p || !ctx.mask.p) {
        ctx.reset_default();
        if (!check(d->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET,
                desc.Format, D3DPOOL_DEFAULT, ctx.scene.out(), nullptr), "create_scene") ||
            !check(ctx.scene.p->GetSurfaceLevel(0, ctx.sceneSurface.out()), "scene_surface") ||
            !check(d->CreateTexture(desc.Width, desc.Height, 1, 0,
                D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, ctx.mask.out(), nullptr), "create_mask")) {
            ctx.reset_default(); return result;
        }
        ctx.width = desc.Width; ctx.height = desc.Height; ctx.format = desc.Format;
    }
    if (ctx.sceneSurface.p == originalTargets[0].p) { reject("scene_alias"); return result; }
    auto& failed=resize?scaled.transitionShaderFailed:ctx.transitionShaderFailed;
    if(!(resize?scaled.pixel.p:ctx.pixel.p)&&!check(d->CreatePixelShader(reinterpret_cast<const DWORD*>(resize?GPUMaskZoomPS:MaskedZoomPS),resize?scaled.pixel.out():ctx.pixel.out()),"create_ps"))return result;
    if(transitionActive&&(failed||(!(resize?scaled.transitionPixel.p:ctx.transitionPixel.p)&&FAILED(d->CreatePixelShader(
            reinterpret_cast<const DWORD*>(resize?GPUMaskZoomTransitionPS:MaskedZoomTransitionPS),resize?scaled.transitionPixel.out():ctx.transitionPixel.out()))))){
        failed=true;transitionActive=false;transitionShaderFallback=true;
    }
    D3DLOCKED_RECT locked{};
    if (!check(ctx.mask.p->LockRect(0, &locked, nullptr, 0), "lock_mask")) return result;
    for (UINT y = 0; y < mask.height; ++y) {
        auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(locked.pBits) + size_t(y) * locked.Pitch);
        for (UINT x = 0; x < mask.width; ++x) row[x] = mask.pixels[size_t(y) * mask.width + x] ? 0xffffffffu : 0;
    }
    if (!check(ctx.mask.p->UnlockRect(0), "unlock_mask")) return result;
    if (!settings.worldScene&&!check(d->StretchRect(originalTargets[0].p, nullptr, ctx.sceneSurface.p, nullptr,
        D3DTEXF_NONE), "snapshot_scene")) return result;
    ++ctx.snapshotSerial;
    if (fail == FailPoint::after_snapshot) { result.hr = E_FAIL; result.stage = "injected_after_snapshot"; return result; }
    }else if(ctx.width!=desc.Width||ctx.height!=desc.Height||ctx.format!=desc.Format){
        reject("snapshot_domain_changed");return result;
    }
    ctx.activeFeatherPixels=resolvedFeather;
    if (!check(d->CreateStateBlock(D3DSBT_ALL, state.out()), "create_stateblock")) return result;
    // Legacy callers keep their previous binding path. The new observation
    // route uses a proven native device and must keep discardable DS bound
    // across the entire operation, including this depth-disabled screen pass.
    bool ready = domain.preserveDepthBinding||check(d->SetDepthStencilSurface(nullptr),"detach_source_depth");
    for (UINT i = 1; i < slots && ready; ++i) ready = check(d->SetRenderTarget(i, nullptr), "detach_mrt");
    const D3DVIEWPORT9 full{0, 0, mask.width, mask.height, 0.f, 1.f};
    const auto& lensViewport=copyColor?domain.viewport:viewport;
    const auto& lensScissor=copyColor?replay->scissor:scissor;
    const bool lensScissorEnabled=copyColor?replay->scissorEnabled:scissorEnabled;
    const float left=(std::max)(float(lensViewport.X),lensScissorEnabled?float(lensScissor.left):0.f);
    const float top=(std::max)(float(lensViewport.Y),lensScissorEnabled?float(lensScissor.top):0.f);
    const float right=(std::min)(float(lensViewport.X+lensViewport.Width),lensScissorEnabled?float(lensScissor.right):float(mask.width));
    const float bottom=(std::min)(float(lensViewport.Y+lensViewport.Height),lensScissorEnabled?float(lensScissor.bottom):float(mask.height));
    const bool radialActive=settings.spatialPercent>0&&settings.spatialPercent<=100&&bf2oe_radial::within(settings.radial,settings.centerX,settings.centerY,left,top,right,bottom);
    const float thermalMode=settings.enemyHighlight?2.f:settings.thermal?1.f:0.f;
    float value[28]{(settings.centerX + .5f) / mask.width,
        (settings.centerY + .5f) / mask.height, 1.f/settings.ratio, thermalMode,
        float(mask.width),float(mask.height),resolvedFeather,settings.opacity,left,top,right,bottom,
        0,0,0,0,0,0,0,0,0,0,0,0,
        radialActive?1.f/settings.radial.radiusX:0.f,radialActive?1.f/settings.radial.radiusY:0.f,
        radialActive?settings.spatialPercent*.01f:0.f,radialActive?1.f:0.f};
    if(resize){
        // Match the GPU compositor's c1..c5 layout on the managed mask.
        const auto& b=settings.fallbackBounds;
        const float w=float(mask.width),h=float(mask.height);
        value[6]=1.f/(1.f+settings.fallbackScale*.01f);
        value[8]=b.x0/w;value[9]=b.y0/h;value[10]=b.x1/w;value[11]=b.y1/h;
        value[12]=left/w;value[13]=top/h;value[14]=right/w;value[15]=bottom/h;
        value[16]=w;value[17]=h;value[18]=(b.x0+b.x1)*.5f;value[19]=(b.y0+b.y1)*.5f;
        value[20]=resolvedFeather;value[21]=settings.opacity;
    }
    if(transitionActive)
        bf2oe_gpu_zoom::transition_control(value+24,settings.spatialPercent,float(settings.fallbackScale));
    ready = ready && check(d->SetViewport(&full), "set_viewport") &&
        check(d->SetVertexShader(nullptr), "set_vs") &&
        check(d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1), "set_fvf") &&
        check(d->SetStreamSourceFreq(0, 1), "set_stream_frequency") &&
        check(d->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0), "set_texcoord") &&
        check(d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE), "set_texcoord_transform") &&
        check(d->SetPixelShader(resize?(transitionActive?scaled.transitionPixel.p:scaled.pixel.p):(transitionActive?ctx.transitionPixel.p:ctx.pixel.p)), "set_ps") &&
        check(d->SetPixelShaderConstantF(0, value, 7), "set_center_ratio") &&
        check(d->SetTexture(0, settings.worldScene?settings.worldScene:ctx.scene.p), "set_scene") &&
        check(d->SetTexture(1, ctx.mask.p), "set_mask");
    if(ready&&postProcessed)ready=bf2oe_gpu_zoom::bind_heat_texture(d,settings.heat,settings.thermalStyle,
        settings.enemyHighlight,settings.enemyColor,check);
    if(ready&&transitionActive)
        ready=check(d->SetPixelShaderConstantF(7,settings.transitionBounds,1),"set_gpu_radial_bounds");
    // Scene and lens mask do not use the heat sampler.
    for (UINT i = 0; i < 2u && ready; ++i) {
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
            result.maskPath="cpu_upload";
            if(transitionActive){result.edgeReserve=value[25];result.largeReserve=value[26];}
        }
        if (result.drawn) result.stage = transitionShaderFallback?"drawn_transition_shader_fallback":"drawn";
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
        prepared->owner=&ctx;prepared->serial=ctx.snapshotSerial;prepared->viewport=domain.viewport;prepared->settings=settings;
        prepared->settings.featherPixels=ctx.activeFeatherPixels;
        prepared->preserveDepthBinding=domain.preserveDepthBinding;
        ctx.replayReady=true;
    }
    return result;
}
// Cache storage only. Admission and the explicitly requested three-frame lease
// (same owner/draw/mode/view/settings) are enforced by the Device caller.
struct MaskCache {
    Ref<IDirect3DTexture9> texture;
    Ref<IDirect3DSurface9> surface,upload;
    UINT width=0,height=0; // Full-resolution coordinate domain.
    UINT displayDivisor=1;
    UINT displayWidth=0,displayHeight=0; // Explicit resource/layout cache key.
    bf2oe_region::Bounds footprint{};
    bool ready=false;uint64_t serial=0;
    explicit operator bool()const{return ready&&texture.p&&surface.p&&bf2oe_display_mask::valid_divisor(displayDivisor)&&
        displayWidth==bf2oe_display_mask::extent(width,displayDivisor)&&
        displayHeight==bf2oe_display_mask::extent(height,displayDivisor);}
    void clear(){ready=false;++serial;}
    void reset_default(){clear();upload.reset();surface.reset();texture.reset();width=height=displayWidth=displayHeight=0;displayDivisor=1;footprint={};}
    void reset_all(){reset_default();}
};
// Internal integration seam only: no public settings ABI or host UI is invented.
// Call under the Device mutex BEFORE evaluating a reuse lease. Also clear the
// Device's cacheValid flag on true; any outstanding Replay serial is revoked.
inline bool configure_display_divisor(MaskCache& cache,Context& ctx,UINT& active,int64_t requested){
    const UINT next=bf2oe_display_mask::sanitize_divisor(requested);
    if(active==next)return false;
    active=next;cache.reset_default();ctx.reset_default();return true;
}
struct CacheResult {bool eligible=false,restored=true;HRESULT hr=S_FALSE;const char* stage="not_started";};
inline CacheResult prepare_cache(IDirect3DDevice9* d,MaskCache& cache,UINT width,UINT height,UINT divisor=1){
    CacheResult result;cache.clear();auto check=[&](HRESULT h,const char* stage){if(FAILED(h)){result.hr=h;result.stage=stage;return false;}return true;};
    if(!d||!width||!height){result.hr=E_INVALIDARG;result.stage="cache_dimensions";return result;}
    divisor=bf2oe_display_mask::sanitize_divisor(divisor);
    const UINT dw=bf2oe_display_mask::extent(width,divisor),dh=bf2oe_display_mask::extent(height,divisor);
    if(cache.displayDivisor!=divisor||cache.width!=width||cache.height!=height||cache.displayWidth!=dw||cache.displayHeight!=dh||!cache.texture.p||!cache.surface.p){
        if(!bf2oe_gpu_surface::allows(d,dw,dh,4,0,bf2oe_gpu_surface::ColorTargetBudget)){
            result.hr=D3DERR_NOTAVAILABLE;result.stage="cache_target_budget";return result;
        }
        cache.reset_default();if(!check(d->CreateTexture(dw,dh,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,cache.texture.out(),nullptr),"create_mask_cache")||
            !check(cache.texture.p->GetSurfaceLevel(0,cache.surface.out()),"mask_cache_surface")){cache.reset_default();return result;}
        cache.width=width;cache.height=height;cache.displayWidth=dw;cache.displayHeight=dh;cache.displayDivisor=divisor;
    }
    result.hr=S_OK;result.stage="cache_prepared";return result;
}
inline CacheResult cache_gpu(IDirect3DDevice9* d,MaskCache& cache,const gpu_summary::View& view){
    cache.clear();CacheResult result;
    if(!gpu_summary::valid(view,d)){result.stage="cache_current_summary_ticket";return result;}
    result=prepare_cache(d,cache,view.width,view.height);if(FAILED(result.hr))return result;
    Ref<IDirect3DSurface9> source;HRESULT h=view.texture->GetSurfaceLevel(0,source.out());
    if(SUCCEEDED(h))h=d->StretchRect(source.p,nullptr,cache.surface.p,nullptr,D3DTEXF_NONE);
    if(FAILED(h)){result.hr=h;result.stage="cache_current_gpu_copy";return result;}
    cache.footprint=view.bounds;cache.ready=true;result.eligible=true;result.hr=S_OK;result.stage="cached_current_gpu_mask";return result;
}
// selected.pixels is the original selector's ALREADY SCALED 0/1 mask. An exact
// SYSTEMMEM upload is used because a MANAGED texture is not StretchRect input.
inline CacheResult cache_cpu(IDirect3DDevice9* d,MaskCache& cache,const MaskView& selected,UINT divisor=bf2oe_display_mask::DefaultDivisor){
    cache.clear();CacheResult result;
    const uint64_t pixels=uint64_t(selected.width)*selected.height;
    if(!selected.pixels||pixels>bf2oe_region::MaxPixels||selected.bytes!=pixels){result.hr=E_INVALIDARG;result.stage="cache_cpu_mask";return result;}
    result=prepare_cache(d,cache,selected.width,selected.height,divisor);if(FAILED(result.hr))return result;
    bf2oe_display_upload::Plan uploadPlan;
    size_t area=0;bf2oe_region::Bounds footprint{selected.width,selected.height,0,0};
    if(cache.displayDivisor!=1){
        const auto status=uploadPlan.prepare(selected.pixels,selected.bytes,selected.width,selected.height,cache.displayDivisor);
        if(status!=bf2oe_display_upload::Status::ready){
            result.hr=status==bf2oe_display_upload::Status::allocation_failed?E_OUTOFMEMORY:E_INVALIDARG;
            result.stage=status==bf2oe_display_upload::Status::nonbinary?"cache_cpu_binary":status==bf2oe_display_upload::Status::empty?"cache_cpu_empty":"cache_cpu_upload_plan";return result;
        }
        const auto b=uploadPlan.footprint();footprint={b.x0,b.y0,b.x1,b.y1};area=uploadPlan.source_area();
    }else{
    for(UINT y=0;y<selected.height;++y)for(UINT x=0;x<selected.width;++x){const auto v=selected.pixels[size_t(y)*selected.width+x];
        if(v>1){result.hr=E_INVALIDARG;result.stage="cache_cpu_binary";return result;}
        if(v){++area;footprint.x0=(std::min)(footprint.x0,x);footprint.y0=(std::min)(footprint.y0,y);
            footprint.x1=(std::max)(footprint.x1,x+1);footprint.y1=(std::max)(footprint.y1,y+1);}}
    if(!area){result.hr=E_INVALIDARG;result.stage="cache_cpu_empty";return result;}
    }
    HRESULT h=S_OK;if(!cache.upload.p)h=d->CreateOffscreenPlainSurface(cache.displayWidth,cache.displayHeight,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,cache.upload.out(),nullptr);
    if(FAILED(h)){result.hr=h;result.stage="create_cache_upload";return result;}
    D3DLOCKED_RECT locked{};h=cache.upload.p->LockRect(&locked,nullptr,0);if(FAILED(h)){result.hr=h;result.stage="lock_cache_upload";return result;}
    size_t displayArea=0;bool fillValid=true;
    if(cache.displayDivisor!=1){
        const size_t pitch=locked.Pitch>0?size_t(locked.Pitch):0;
        fillValid=pitch&&cache.displayHeight<=(std::numeric_limits<size_t>::max)()/pitch;
        if(fillValid)fillValid=uploadPlan.fill(locked.pBits,pitch*cache.displayHeight,pitch,displayArea)==bf2oe_display_upload::Status::ready;
    }else{
    for(UINT y=0;y<cache.displayHeight;++y){auto* row=reinterpret_cast<DWORD*>(static_cast<char*>(locked.pBits)+size_t(y)*locked.Pitch);
        for(UINT x=0;x<cache.displayWidth;++x){const bool on=cache.displayDivisor==1?selected.pixels[size_t(y)*cache.width+x]!=0:
                bf2oe_display_mask::covered(selected.pixels,cache.width,cache.height,x,y,cache.displayDivisor);
            row[x]=on?0xFFFFFFFFu:0;displayArea+=on?1:0;}}
    }
    h=cache.upload.p->UnlockRect();
    if(!fillValid&&SUCCEEDED(h)){result.hr=E_INVALIDARG;result.stage="cache_cpu_upload_layout";return result;}
    // A thin accepted lens can vanish under conservative reduction. Keep the
    // cache invalid and let the caller render the original full-resolution mask.
    if(SUCCEEDED(h)&&!displayArea){result.hr=S_FALSE;result.stage="cache_reduced_empty_original_path";return result;}
    if(SUCCEEDED(h))h=d->UpdateSurface(cache.upload.p,nullptr,cache.surface.p,nullptr);
    if(FAILED(h)){result.hr=h;result.stage="update_cache_upload";return result;}
    cache.footprint=footprint;cache.ready=true;result.eligible=true;result.hr=S_OK;result.stage="cached_selected_cpu_display_mask";return result;
}
inline Result render_gpu_data(IDirect3DDevice9* d,Context& ctx,IDirect3DTexture9* texture,UINT width,UINT height,
        const bf2oe_region::Bounds& bounds,const Domain& domain,const Settings& settings,int regionPercent,FailPoint fail,Replay* prepared,UINT divisor=1,bool preScaled=false){
    if(prepared)prepared->clear();ctx.replayReady=false;Result result;
    // This backend's copied mask/snapshot are an independent resource domain.
    bf2oe_gpu_zoom::Settings gs{};gs.centerX=settings.centerX;gs.centerY=settings.centerY;gs.ratio=settings.ratio;
    gs.worldScene=settings.worldScene;gs.thermal=settings.thermal;gs.heat=settings.heat;
    gs.enemyHighlight=settings.enemyHighlight;gs.enemyColor=settings.enemyColor;
    gs.thermalStyle=settings.thermalStyle;
    gs.maximumExtentPercent=settings.maximumExtentPercent;gs.liveBounds=settings.liveBounds;gs.seedRows=settings.seedRows;gs.liveFeatherRequest=settings.featherPixels;gs.opacity=settings.opacity;gs.radial=settings.radial;gs.spatialPercent=settings.spatialPercent;gs.preScaled=preScaled;for(unsigned i=0;i<4;++i)gs.transitionBounds[i]=settings.transitionBounds[i];
    gs.recoveryMask=settings.recoveryMask;gs.recoveryBounds=settings.recoveryBounds;
    gs.featherPixels=resolve_feather_pixels(settings.featherPixels,
        float((std::min)(bounds.x1-bounds.x0,bounds.y1-bounds.y0))*(!preScaled&&regionPercent&&!settings.thermal&&!settings.enemyHighlight?1.f+regionPercent*.01f:1.f));
    gs.bounds[0]=float(bounds.x0);gs.bounds[1]=float(bounds.y0);gs.bounds[2]=float(bounds.x1);gs.bounds[3]=float(bounds.y1);
    gs.scalePercent=float(regionPercent);gs.clip[0]=float(domain.viewport.X);gs.clip[1]=float(domain.viewport.Y);
    gs.clip[2]=float(domain.viewport.X+domain.viewport.Width);gs.clip[3]=float(domain.viewport.Y+domain.viewport.Height);
    DWORD enabled=FALSE;RECT scissor{};HRESULT h=d->GetRenderState(D3DRS_SCISSORTESTENABLE,&enabled);
    if(SUCCEEDED(h)&&enabled)h=d->GetScissorRect(&scissor);
    if(FAILED(h)){result.hr=h;result.stage="gpu_mask_source_clip";return result;}
    if(enabled){gs.clip[0]=(std::max)(gs.clip[0],float(scissor.left));gs.clip[1]=(std::max)(gs.clip[1],float(scissor.top));
        gs.clip[2]=(std::min)(gs.clip[2],float(scissor.right));gs.clip[3]=(std::min)(gs.clip[3],float(scissor.bottom));}
    const bf2oe_gpu_zoom::MaskView mask{width,height,texture,nullptr,size_t(width)*height,divisor};
    const auto r=bf2oe_gpu_zoom::render(d,ctx.gpu,mask,{domain.target,domain.depth,domain.viewport,domain.preserveDepthBinding},gs,
        static_cast<bf2oe_gpu_zoom::FailPoint>(fail),prepared?&prepared->gpu:nullptr);
    result=r;
    if(prepared&&r.drawn&&r.restored&&SUCCEEDED(r.hr)){
        ++ctx.snapshotSerial;prepared->owner=&ctx;prepared->serial=ctx.snapshotSerial;prepared->gpuActive=true;ctx.replayReady=true;
    }
    return result;
}
// N-01 full-screen thermal fallback. One cached all-white mask in current target
// dimensions; the caller presents it only at the verified HUD-pre stage so HUD/UI
// drawn afterwards is never graded. Device reset/dimension changes release it via
// Context::reset_all/reset_default. No prepared token or lens replay is produced.
inline Result render_fullscreen_thermal(IDirect3DDevice9* d,Context& ctx,const Domain& domain,
        const Settings& settings){
    Result result;
    if(!d||!domain.target){result.hr=E_INVALIDARG;result.stage="fullscreen_thermal_domain";return result;}
    D3DSURFACE_DESC desc{};
    if(FAILED(domain.target->GetDesc(&desc))){result.hr=E_FAIL;result.stage="fullscreen_thermal_target_desc";return result;}
    if(desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8){
        result.hr=D3DERR_NOTAVAILABLE;result.stage="fullscreen_thermal_target_format";return result;}
    if(!desc.Width||!desc.Height||!bf2oe_gpu_surface::allows(d,desc.Width,desc.Height,4,0,
        bf2oe_gpu_surface::ColorTargetBudget)){
        result.hr=D3DERR_NOTAVAILABLE;result.stage="fullscreen_thermal_mask_budget";return result;}
    if(!ctx.fullScreenMask.p||ctx.fullScreenWidth!=desc.Width||ctx.fullScreenHeight!=desc.Height){
        ctx.fullScreenMask.reset();ctx.fullScreenWidth=ctx.fullScreenHeight=0;
        Ref<IDirect3DSurface9> surface;
        HRESULT h=d->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,
            D3DPOOL_DEFAULT,ctx.fullScreenMask.out(),nullptr);
        if(SUCCEEDED(h))h=ctx.fullScreenMask.p->GetSurfaceLevel(0,surface.out());
        if(SUCCEEDED(h))h=surface.p?d->ColorFill(surface.p,nullptr,0xffffffffu):E_FAIL;
        if(FAILED(h)){ctx.fullScreenMask.reset();result.hr=h;result.stage="fullscreen_thermal_mask";return result;}
        ctx.fullScreenWidth=desc.Width;ctx.fullScreenHeight=desc.Height;
    }
    return render_gpu_data(d,ctx,ctx.fullScreenMask.p,desc.Width,desc.Height,
        {0,0,desc.Width,desc.Height},domain,settings,0,FailPoint::none,nullptr);
}
// Current-draw overload retained for an uncached update-frame fallback.
inline Result render_gpu(IDirect3DDevice9* d,Context& ctx,const gpu_summary::View& view,
        const Domain& domain,const Settings& settings,int regionPercent,
        FailPoint fail=FailPoint::none,Replay* prepared=nullptr){
    if(!gpu_summary::valid(view,d)||regionPercent < -50||regionPercent>50){
        if(prepared)prepared->clear();ctx.replayReady=false;Result r;r.hr=S_FALSE;r.stage="gpu_mask_ticket_or_scale";return r;}
    return render_gpu_data(d,ctx,view.texture,view.width,view.height,view.bounds,domain,settings,regionPercent,fail,prepared);
}
// Every call copies only GPU color data and takes a NEW scene snapshot. It does
// not retain/reuse a camera/FOV permission. Replay is a fresh per-call token.
inline Result render_cached(IDirect3DDevice9* d,Context& ctx,const MaskCache& cache,
        const Domain& domain,const Settings& settings,int regionPercent,
        FailPoint fail=FailPoint::none,Replay* prepared=nullptr){
    if(!cache||regionPercent < -50||regionPercent>50){if(prepared)prepared->clear();ctx.replayReady=false;Result r;r.hr=S_FALSE;r.stage="mask_cache_unavailable";return r;}
    return render_gpu_data(d,ctx,cache.texture.p,cache.width,cache.height,cache.footprint,domain,settings,regionPercent,fail,prepared,cache.displayDivisor);
}
inline Result redraw(IDirect3DDevice9* d,Context& ctx,const Replay& prepared){
    if(prepared.gpuActive){
        if(!ctx.replayReady||prepared.owner!=&ctx||prepared.serial!=ctx.snapshotSerial){Result r;r.hr=E_INVALIDARG;r.stage="snapshot_ticket";return r;}
        ctx.replayReady=false;const auto r=bf2oe_gpu_zoom::redraw(d,ctx.gpu,prepared.gpu);return r;
    }
    if(!ctx.replayReady||prepared.owner!=&ctx||prepared.serial!=ctx.snapshotSerial||!prepared.target.p){
        Result rejected;rejected.hr=E_INVALIDARG;rejected.stage="snapshot_ticket";return rejected;
    }
    ctx.replayReady=false; // Exactly once; never adopt another draw's snapshot.
    const MaskView mask{ctx.width,ctx.height,nullptr,size_t(ctx.width)*ctx.height};
    return render_impl(d,ctx,mask,{prepared.target.p,prepared.depth.p,prepared.viewport,prepared.preserveDepthBinding},prepared.settings,FailPoint::none,&prepared,nullptr);
}
inline Result restore_lens_color(IDirect3DDevice9* d,Context& ctx,const Replay& prepared,IDirect3DTexture9* color,
        IDirect3DSurface9* provenOutput=nullptr){
    if(!color||!prepared.owner||prepared.owner!=&ctx||prepared.serial!=ctx.snapshotSerial){
        Result r;r.hr=E_INVALIDARG;r.stage="post_lens_color_ticket";return r;
    }
    if(prepared.gpuActive){
        const auto result=bf2oe_gpu_zoom::restore_lens_color(d,ctx.gpu,prepared.gpu,color,provenOutput);
        return result;
    }
    auto settings=prepared.settings;
    settings.worldScene=color;settings.thermal=settings.enemyHighlight=false;settings.heat=nullptr;
    settings.ratio=1.f;settings.fallbackScale=0;settings.featherPixels=0.f;settings.spatialPercent=0;
    const MaskView mask{ctx.width,ctx.height,nullptr,size_t(ctx.width)*ctx.height};
    return render_impl(d,ctx,mask,{provenOutput?provenOutput:prepared.target.p,nullptr,prepared.viewport,true},settings,
        FailPoint::none,&prepared,nullptr,true);
}
} // namespace masked_zoom
