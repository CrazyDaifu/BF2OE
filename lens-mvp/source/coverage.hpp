#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <vector>
#include <cstring>
#include "coverage_shader.hpp"

// Private raster coverage only. This does not identify a lens or decode BF2 depth.
namespace coverage {
template<class T> struct Ref {
    T* p = nullptr;
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    Ref(Ref&& other) noexcept : p(other.p) { other.p = nullptr; }
    ~Ref() { reset(); }
    void reset() { if (p) { T* old = p; p = nullptr; old->Release(); } }
    T** out() { reset(); return &p; }
};
struct DrawArgs {
    D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST;
    INT base = 0;
    UINT minimum = 0, vertices = 0, first = 0, primitives = 0;
};
struct Image { UINT width = 0, height = 0; std::vector<uint32_t> argb; };
struct Result {
    bool captured = false, restored = true;
    HRESULT hr = S_OK;
    const char* stage = "not_started";
};
// Self-owned fixture points; production always uses none.
enum class FailPoint { none, after_target, before_draw, after_draw };
struct Context {
    Ref<IDirect3DTexture9> texture;
    Ref<IDirect3DSurface9> surface, depth, system;
    Ref<IDirect3DPixelShader9> pixel;
    UINT width = 0, height = 0, lastID = 0;
    D3DFORMAT depthFormat = D3DFMT_UNKNOWN;
    bool frameCleared = false;
    void begin_frame() { lastID = 0; frameCleared = false; }
    void reset_default() {
        system.reset(); depth.reset(); surface.reset(); texture.reset();
        width = height = 0; depthFormat = D3DFMT_UNKNOWN; begin_frame();
    }
    void reset_all() { reset_default(); pixel.reset(); }
};

inline Result capture(IDirect3DDevice9* d, Context& ctx, const DrawArgs& args,
                      UINT id, FailPoint fail = FailPoint::none) {
    Result result;
    auto check = [&](HRESULT hr, const char* stage) {
        if (FAILED(hr)) { result.hr = hr; result.stage = stage; return false; }
        return true;
    };
    if (!d || !args.vertices || !args.primitives) {
        result.hr = E_INVALIDARG; result.stage = "input"; return result;
    }
    if (id == 0 || id > 254) {
        result.hr = E_INVALIDARG; result.stage = "capacity"; return result;
    }
    if (id <= ctx.lastID) {
        result.hr = E_INVALIDARG; result.stage = "id_sequence"; return result;
    }
    D3DCAPS9 caps{};
    Ref<IDirect3DSurface9> originalTargets[4], originalDepth;
    Ref<IDirect3DStateBlock9> state;
    D3DVIEWPORT9 viewport{};
    D3DSURFACE_DESC targetDesc{};
    float pixelConstant[4]{};
    DWORD scissorEnabled = FALSE;
    RECT scissorRect{};
    if (!check(d->GetDeviceCaps(&caps), "get_caps")) return result;
    const UINT slots = caps.NumSimultaneousRTs < 4 ? caps.NumSimultaneousRTs : 4;
    if (slots == 0) { result.hr = D3DERR_NOTAVAILABLE; result.stage = "no_target_slots"; return result; }
    for (UINT i = 0; i < slots; ++i) {
        const HRESULT hr = d->GetRenderTarget(i, originalTargets[i].out());
        if (hr == D3DERR_NOTFOUND && i != 0) continue;
        if (!check(hr, "get_target")) return result;
    }
    const HRESULT dh = d->GetDepthStencilSurface(originalDepth.out());
    if (dh != D3DERR_NOTFOUND && !check(dh, "get_depth")) return result;
    if (!originalTargets[0].p) { result.hr = E_INVALIDARG; result.stage = "null_target0"; return result; }
    if (!check(originalTargets[0].p->GetDesc(&targetDesc), "target_desc") ||
        !check(d->GetViewport(&viewport), "get_viewport") ||
        !check(d->GetPixelShaderConstantF(0, pixelConstant, 1), "get_ps_constant") ||
        !check(d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnabled), "get_scissor_enable") ||
        !check(d->GetScissorRect(&scissorRect), "get_scissor_rect")) return result;
    if (!targetDesc.Width || !targetDesc.Height) { result.hr = E_INVALIDARG; result.stage = "target_dimensions"; return result; }
    if (uint64_t(targetDesc.Width) * targetDesc.Height > 4194304u) {
        result.hr = E_INVALIDARG; result.stage = "capture_budget"; return result;
    }
    if (ctx.width != targetDesc.Width || ctx.height != targetDesc.Height || !ctx.surface.p) {
        // A size change within a frame would mix unrelated projections and IDs.
        if (ctx.lastID != 0) { result.hr = E_INVALIDARG; result.stage = "frame_size_changed"; return result; }
        ctx.reset_default();
        Ref<IDirect3D9> api;
        D3DDEVICE_CREATION_PARAMETERS creation{};
        D3DDISPLAYMODE display{};
        if (!check(d->GetDirect3D(api.out()), "get_api")) return result;
        if (!api.p) { result.hr = E_UNEXPECTED; result.stage = "null_api"; return result; }
        if (
            !check(d->GetCreationParameters(&creation), "get_creation") ||
            !check(api.p->GetAdapterDisplayMode(creation.AdapterOrdinal, &display), "adapter_mode")) return result;
        D3DFORMAT selectedDepth = D3DFMT_UNKNOWN;
        for (D3DFORMAT candidate : {D3DFMT_D24X8, D3DFMT_D16}) {
            HRESULT h = api.p->CheckDeviceFormat(creation.AdapterOrdinal, creation.DeviceType,
                display.Format, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, candidate);
            if (h == D3DERR_NOTAVAILABLE) continue;
            if (!check(h, "depth_format_caps")) return result;
            h = api.p->CheckDepthStencilMatch(creation.AdapterOrdinal, creation.DeviceType,
                display.Format, D3DFMT_A8R8G8B8, candidate);
            if (h == D3DERR_NOTAVAILABLE) continue;
            if (!check(h, "depth_match_caps")) return result;
            selectedDepth = candidate; break;
        }
        if (selectedDepth == D3DFMT_UNKNOWN) {
            result.hr = D3DERR_NOTAVAILABLE; result.stage = "depth_format_unavailable"; return result;
        }
        if (!check(d->CreateTexture(targetDesc.Width, targetDesc.Height, 1,
                    D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                    ctx.texture.out(), nullptr), "create_target") ||
            !check(ctx.texture.p->GetSurfaceLevel(0, ctx.surface.out()), "target_surface") ||
            !check(d->CreateDepthStencilSurface(targetDesc.Width, targetDesc.Height,
                    selectedDepth, D3DMULTISAMPLE_NONE, 0, TRUE,
                    ctx.depth.out(), nullptr), "create_depth")) {
            ctx.reset_default(); return result;
        }
        ctx.width = targetDesc.Width; ctx.height = targetDesc.Height;
        ctx.depthFormat = selectedDepth;
    }
    if (!ctx.pixel.p && !check(d->CreatePixelShader(
            reinterpret_cast<const DWORD*>(CoverageIDPS), ctx.pixel.out()), "create_ps")) return result;
    if (!check(d->CreateStateBlock(D3DSBT_ALL, state.out()), "create_stateblock")) return result;

    // Detach the original DSV/MRTs before binding incompatible private surfaces.
    bool ready = check(d->SetDepthStencilSurface(nullptr), "detach_depth");
    for (UINT i = 1; i < slots && ready; ++i)
        ready = check(d->SetRenderTarget(i, nullptr), "detach_mrt");
    ready = ready && check(d->SetRenderTarget(0, ctx.surface.p), "set_target") &&
                    check(d->SetDepthStencilSurface(ctx.depth.p), "set_depth");
    if (ready && fail == FailPoint::after_target) {
        ready = false; result.hr = E_FAIL; result.stage = "injected_after_target";
    }
    if (ready && !ctx.frameCleared) {
        D3DVIEWPORT9 full{0, 0, ctx.width, ctx.height, 0.f, 1.f};
        ready = check(d->SetViewport(&full), "set_clear_viewport") &&
                check(d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE), "disable_clear_scissor") &&
                check(d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
                              0x00000000, 1.f, 0), "clear_private");
        if (ready) ctx.frameCleared = true;
    }
    const float value[4]{float(id) / 255.f, 0.f, 0.f, 1.f};
    ready = ready && check(d->SetViewport(&viewport), "set_draw_viewport") &&
        check(d->SetScissorRect(&scissorRect), "set_draw_scissor_rect") &&
        check(d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnabled), "restore_draw_scissor") &&
        check(d->SetPixelShader(ctx.pixel.p), "set_ps") &&
        check(d->SetPixelShaderConstantF(0, value, 1), "set_id") &&
        check(d->SetRenderState(D3DRS_COLORWRITEENABLE, 15), "color_write") &&
        check(d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE), "srgb_write") &&
        check(d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE), "alpha_test") &&
        check(d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE), "alpha_blend") &&
        check(d->SetRenderState(D3DRS_FOGENABLE, FALSE), "fog") &&
        check(d->SetRenderState(D3DRS_STENCILENABLE, FALSE), "stencil") &&
        check(d->SetRenderState(D3DRS_ZENABLE, TRUE), "z_enable") &&
        check(d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE), "z_write") &&
        check(d->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL), "z_func") &&
        check(d->SetRenderState(D3DRS_DEPTHBIAS, 0), "depth_bias") &&
        check(d->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0), "slope_bias");
    // VS, declaration, VB/IB, stream offsets/frequency, cull and scissor stay native.
    if (ready && fail == FailPoint::before_draw) {
        ready = false; result.hr = E_FAIL; result.stage = "injected_before_draw";
    }
    if (ready) {
        result.captured = check(d->DrawIndexedPrimitive(args.type, args.base,
            args.minimum, args.vertices, args.first, args.primitives), "capture_draw");
        if (result.captured) {
            ctx.lastID = id; result.stage = "captured";
            if (fail == FailPoint::after_draw) { result.hr = E_FAIL; result.stage = "injected_after_draw"; }
        }
    }

    // RT/DS are not included in D3D9 state blocks. Restore all supported MRT slots,
    // including null holes. Apply state last because SetRenderTarget changes viewport.
    HRESULT restoreFailure = S_OK;
    auto restore = [&](HRESULT hr) {
        if (FAILED(hr) && SUCCEEDED(restoreFailure)) restoreFailure = hr;
    };
    restore(d->SetDepthStencilSurface(nullptr));
    for (UINT i = 1; i < slots; ++i) restore(d->SetRenderTarget(i, nullptr));
    restore(d->SetRenderTarget(0, originalTargets[0].p));
    for (UINT i = 1; i < slots; ++i) restore(d->SetRenderTarget(i, originalTargets[i].p));
    restore(d->SetDepthStencilSurface(originalDepth.p));
    restore(state.p->Apply());
    restore(d->SetPixelShaderConstantF(0, pixelConstant, 1));
    restore(d->SetViewport(&viewport));
    result.restored = SUCCEEDED(restoreFailure);
    if (!result.restored) { result.hr = restoreFailure; result.stage = "restore_failed"; }
    return result;
}

// Call after the caller's original EndScene, before resetting this frame.
// LockRect is used only on our own SYSTEMMEM color image, never on VB/IB.
inline Result readback(IDirect3DDevice9* d, Context& ctx, Image& image) {
    Result result;
    image.width = image.height = 0; image.argb.clear();
    auto check = [&](HRESULT hr, const char* stage) {
        if (FAILED(hr)) { result.hr = hr; result.stage = stage; return false; }
        return true;
    };
    if (!d || !ctx.surface.p || !ctx.frameCleared || !ctx.lastID) {
        result.hr = E_UNEXPECTED; result.stage = "no_capture"; return result;
    }
    if (!ctx.system.p && !check(d->CreateOffscreenPlainSurface(ctx.width, ctx.height,
        D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, ctx.system.out(), nullptr), "create_readback")) return result;
    if (!check(d->GetRenderTargetData(ctx.surface.p, ctx.system.p), "read_private_target")) return result;
    try { image.argb.resize(size_t(ctx.width) * size_t(ctx.height)); }
    catch (...) { result.hr = E_OUTOFMEMORY; result.stage = "image_allocate"; return result; }
    D3DLOCKED_RECT locked{};
    if (!check(ctx.system.p->LockRect(&locked, nullptr, D3DLOCK_READONLY), "lock_private_image")) {
        image.argb.clear(); return result;
    }
    for (UINT y = 0; y < ctx.height; ++y)
        std::memcpy(image.argb.data() + size_t(y) * ctx.width,
            static_cast<const uint8_t*>(locked.pBits) + size_t(y) * locked.Pitch,
            size_t(ctx.width) * sizeof(uint32_t));
    if (!check(ctx.system.p->UnlockRect(), "unlock_private_image")) { image.argb.clear(); return result; }
    image.width = ctx.width; image.height = ctx.height;
    result.captured = true; result.stage = "readback"; return result;
}
} // namespace coverage
