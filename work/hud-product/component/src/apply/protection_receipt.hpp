#pragma once
#include <d3d9.h>
#include <cstdint>
namespace hudapply {
// Post-Commit, current owning render callback ONLY. No cached target identity.
enum class ProtectionReason : unsigned {
    Admitted, MissingDevice, DeviceNotReady, CapsUnreadable, CapsUnsupported,
    TargetUnreadable, SwapChainUnreadable, BackBufferUnreadable,
    IdentityUnreadable, NotPrimaryBackBuffer, MrtUnreadable, ExtraMrt,
    DepthWriteUnreadable, DepthWriteEnabled, StencilUnreadable,
    StencilMaskUnreadable, StencilWriteEnabled, DriverFault, Count
};
struct ProtectionReceipt {
    bool admitted=false;
    uintptr_t primaryTarget=0; // diagnostic address only, never dereferenced
    ProtectionReason reason=ProtectionReason::MissingDevice;
};
namespace protection_detail {
#if defined(_MSC_VER)
inline REFIID unknownIID()noexcept{return __uuidof(IUnknown);}
#else
inline auto unknownIID()noexcept -> decltype((IID_IUnknown)){return IID_IUnknown;}
#endif
struct References {
    IDirect3DSurface9* target=nullptr;
    IDirect3DSwapChain9* chain=nullptr;
    IDirect3DSurface9* back=nullptr;
    IUnknown* targetIdentity=nullptr;
    IUnknown* backIdentity=nullptr;
    IDirect3DSurface9* extra=nullptr;
};
template<class T> inline bool release(T*& p) noexcept {
    bool ok=true;
    if(p){
#if defined(_MSC_VER)
        __try {p->Release();}
        __except(EXCEPTION_EXECUTE_HANDLER){ok=false;}
#else
        p->Release();
#endif
        p=nullptr;
    }
    return ok;
}
inline bool releaseAll(References& r) noexcept {
    bool ok=true;
    // Evaluate every release even if an earlier driver call faulted.
    ok=release(r.extra)&&ok;ok=release(r.backIdentity)&&ok;
    ok=release(r.targetIdentity)&&ok;ok=release(r.back)&&ok;
    ok=release(r.chain)&&ok;ok=release(r.target)&&ok;
    return ok;
}
inline ProtectionReason query(IDirect3DDevice9* device,References& r) noexcept {
    if(!device)return ProtectionReason::MissingDevice;
    // On failed Reset/lost state, absolutely no subsequent Get/Set state calls.
    if(device->TestCooperativeLevel()!=D3D_OK)return ProtectionReason::DeviceNotReady;
    D3DCAPS9 caps={};
    if(FAILED(device->GetDeviceCaps(&caps)))return ProtectionReason::CapsUnreadable;
    if(caps.NumSimultaneousRTs<1||caps.NumSimultaneousRTs>4)return ProtectionReason::CapsUnsupported;
    if(FAILED(device->GetRenderTarget(0,&r.target))||!r.target)return ProtectionReason::TargetUnreadable;
    if(FAILED(device->GetSwapChain(0,&r.chain))||!r.chain)return ProtectionReason::SwapChainUnreadable;
    if(FAILED(r.chain->GetBackBuffer(0,D3DBACKBUFFER_TYPE_MONO,&r.back))||!r.back)return ProtectionReason::BackBufferUnreadable;
    if(FAILED(r.target->QueryInterface(unknownIID(),reinterpret_cast<void**>(&r.targetIdentity)))||!r.targetIdentity||
       FAILED(r.back->QueryInterface(unknownIID(),reinterpret_cast<void**>(&r.backIdentity)))||!r.backIdentity)
        return ProtectionReason::IdentityUnreadable;
    if(r.targetIdentity!=r.backIdentity)return ProtectionReason::NotPrimaryBackBuffer;
    for(DWORD slot=1;slot<caps.NumSimultaneousRTs;++slot){
        const HRESULT hr=device->GetRenderTarget(slot,&r.extra);
        // Only the API's explicit not-bound result is accepted. A returned ref,
        // even alongside NOTFOUND, is contradictory and rejected/released.
        if(hr==D3DERR_NOTFOUND&&!r.extra)continue;
        if(FAILED(hr))return ProtectionReason::MrtUnreadable;
        if(r.extra)return ProtectionReason::ExtraMrt;
        return ProtectionReason::MrtUnreadable; // success/null is not proof
    }
    DWORD value=0;
    if(FAILED(device->GetRenderState(D3DRS_ZWRITEENABLE,&value)))return ProtectionReason::DepthWriteUnreadable;
    if(value!=FALSE)return ProtectionReason::DepthWriteEnabled;
    // Deliberately do NOT reject ZENABLE/ZFUNC: read-only depth tests are allowed.
    if(FAILED(device->GetRenderState(D3DRS_STENCILENABLE,&value)))return ProtectionReason::StencilUnreadable;
    if(value!=FALSE){
        if(FAILED(device->GetRenderState(D3DRS_STENCILWRITEMASK,&value)))return ProtectionReason::StencilMaskUnreadable;
        if(value!=0)return ProtectionReason::StencilWriteEnabled;
    }
    return ProtectionReason::Admitted;
}
} // namespace protection_detail
inline ProtectionReceipt captureProtection(IDirect3DDevice9* device) noexcept {
    protection_detail::References refs;
    ProtectionReceipt result;
#if defined(_MSC_VER)
    __try {result.reason=protection_detail::query(device,refs);}
    __except(EXCEPTION_EXECUTE_HANDLER){result.reason=ProtectionReason::DriverFault;}
#else
    result.reason=protection_detail::query(device,refs);
#endif
    if(result.reason==ProtectionReason::Admitted)result.primaryTarget=reinterpret_cast<uintptr_t>(refs.target);
    if(!protection_detail::releaseAll(refs))result.reason=ProtectionReason::DriverFault;
    result.admitted=result.reason==ProtectionReason::Admitted;
    return result;
}
} // namespace hudapply
