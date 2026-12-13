#pragma once
#include "coverage.hpp"
#include "mcx_lens_selection.hpp"
#include <cstring>

namespace bf2oe_current_bounds {
struct Context {coverage::Ref<IDirect3DSurface9> system;void reset(){system.reset();}};
struct Result {
    bf2oe_mcx_lens::Coverage coverage=bf2oe_mcx_lens::Coverage::Invalid;
    float box[4]{};HRESULT hr=S_FALSE;const char* stage="mcx_current_bounds_unavailable";
};
// Reads only the 1x1 reduction made for this current draw, after state restore.
// No shader/target/depth mutation and no stale surface fallback on any failure.
inline Result read(IDirect3DDevice9* device,Context& context,IDirect3DTexture9* texture,
        UINT width,UINT height){
    Result out;coverage::Ref<IDirect3DSurface9> source;D3DSURFACE_DESC desc{};
    if(!device||!texture){out.hr=E_INVALIDARG;return out;}
    if(FAILED(out.hr=texture->GetSurfaceLevel(0,source.out())))return out;
    if(!source.p){out.hr=E_UNEXPECTED;return out;}
    if(FAILED(out.hr=source.p->GetDesc(&desc)))return out;
    if(desc.Width!=1||desc.Height!=1||desc.Format!=D3DFMT_A32B32G32R32F||desc.MultiSampleType!=D3DMULTISAMPLE_NONE){out.hr=E_INVALIDARG;return out;}
    if(!context.system.p&&FAILED(out.hr=device->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,
            D3DPOOL_SYSTEMMEM,context.system.out(),nullptr)))return out;
    if(!context.system.p){out.hr=E_UNEXPECTED;return out;}
    if(FAILED(out.hr=device->GetRenderTargetData(source.p,context.system.p)))return out;
    D3DLOCKED_RECT locked{};
    if(FAILED(out.hr=context.system.p->LockRect(&locked,nullptr,D3DLOCK_READONLY)))return out;
    const bool valid=locked.pBits&&locked.Pitch>=16;
    if(valid)std::memcpy(out.box,locked.pBits,sizeof(out.box));
    if(FAILED(out.hr=context.system.p->UnlockRect()))return out;
    if(!valid){out.hr=E_UNEXPECTED;return out;}
    out.coverage=bf2oe_mcx_lens::coverage(out.box,width,height);
    out.hr=S_OK;
    out.stage=out.coverage==bf2oe_mcx_lens::Coverage::Nonempty?"mcx_current_bounds_nonempty":
        out.coverage==bf2oe_mcx_lens::Coverage::Empty?"mcx_current_bounds_empty":"mcx_current_bounds_invalid";
    return out;
}
}
