#pragma once
#include <d3d9.h>
#include "../p0b/position_authority.hpp"
#include <cstdint>
#include <cstring>

namespace hudapply {
namespace position_probe_detail {
// Keep SEH leaves free of STL objects and C++ cleanup (MSVC C2712).
// They only read device state; a reporting failure must not escape to APPLY.
inline HRESULT function(IDirect3DVertexShader9* shader,void* data,UINT* bytes) {
#if defined(_MSC_VER)
    __try {return shader->GetFunction(data,bytes);}
    __except(EXCEPTION_EXECUTE_HANDLER){return E_FAIL;}
#else
    return shader->GetFunction(data,bytes);
#endif
}
inline HRESULT constants(IDirect3DDevice9* device,UINT slot,float* data,UINT count) {
#if defined(_MSC_VER)
    __try {return device->GetVertexShaderConstantF(slot,data,count);}
    __except(EXCEPTION_EXECUTE_HANDLER){return E_FAIL;}
#else
    return device->GetVertexShaderConstantF(slot,data,count);
#endif
}
inline HRESULT booleans(IDirect3DDevice9* device,BOOL* data) {
#if defined(_MSC_VER)
    __try {return device->GetVertexShaderConstantB(0,data,16);}
    __except(EXCEPTION_EXECUTE_HANDLER){return E_FAIL;}
#else
    return device->GetVertexShaderConstantB(0,data,16);
#endif
}
inline HRESULT shader(IDirect3DDevice9* device,IDirect3DVertexShader9** value) {
#if defined(_MSC_VER)
    __try {return device->GetVertexShader(value);}
    __except(EXCEPTION_EXECUTE_HANDLER){return E_FAIL;}
#else
    return device->GetVertexShader(value);
#endif
}
inline HRESULT release(IDirect3DVertexShader9* value) {
#if defined(_MSC_VER)
    __try {value->Release();return S_OK;}
    __except(EXCEPTION_EXECUTE_HANDLER){return E_FAIL;}
#else
    value->Release();return S_OK;
#endif
}
inline HRESULT safeRelease(IDirect3DVertexShader9*& value) noexcept {
    IDirect3DVertexShader9* owned=value;value=nullptr;
    if(!owned)return S_OK;
    try {return release(owned);}catch(...){return E_FAIL;}
}
inline void firstFailure(HRESULT& result,HRESULT next) noexcept {
    if(SUCCEEDED(result)&&FAILED(next))result=next;
}
} // namespace position_probe_detail

// Bounded, reporting-only capture on the existing serialized owning callback.
// No authority, admission, shader rewrite, device setter, draw or file output.
// Pointer values describe observations only; they are never binding evidence.
struct PositionProbe {
    std::vector<hudp0::Word> originalWords;
    // Existing shader-cache bytes, captured before clone creation. This is
    // not the complete shader+constants snapshot represented by originalCaptured.
    std::vector<hudp0::Word> inspectedWords;
    uintptr_t inspectedShader=0;
    // Independent diagnostic snapshot at the inspected-shader boundary. It
    // remains distinct from originalCaptured, clone and binding evidence.
    std::vector<hudp0::Vec4> inspectedConstants;
    std::array<BOOL,16> inspectedBooleans{};
    bool inspectedConstantsCaptured=false,inspectedBooleansCaptured=false;
    HRESULT inspectedConstantsHr=E_FAIL,inspectedBooleansHr=E_FAIL;
    std::vector<hudp0::Vec4> constants;
    std::array<BOOL,16> booleans{};
    hudp0::Matrix selected{},bound{};
    uintptr_t originalShader=0,cloneShader=0;
    UINT constantBase=0;
    bool originalCaptured=false,boolsCaptured=false,boundObserved=false;
    bool shaderMatched=false,constantsMatched=false;
    HRESULT originalHr=E_FAIL,boundHr=E_FAIL;

    void clearInspection()noexcept {
        inspectedWords.clear();inspectedShader=0;inspectedConstants.clear();inspectedBooleans.fill(FALSE);
        inspectedConstantsCaptured=inspectedBooleansCaptured=false;inspectedConstantsHr=inspectedBooleansHr=E_FAIL;
    }
    void inspected(const std::vector<hudp0::Word>& words,IDirect3DVertexShader9* shader)noexcept {
        clearInspection();if(!shader||words.empty()||words.size()>4096)return;
        try {inspectedWords=words;inspectedShader=reinterpret_cast<uintptr_t>(shader);}
        catch(...) {clearInspection();}
    }
    void inspectedState(IDirect3DDevice9* device,const D3DCAPS9& caps)noexcept {
        if(!device||!inspectedShader||inspectedWords.empty())return;
        try {
            const UINT count=caps.MaxVertexShaderConst>256?256:caps.MaxVertexShaderConst;
            if(count){inspectedConstants.resize(count);
                inspectedConstantsHr=position_probe_detail::constants(device,0,inspectedConstants[0].data(),count);
                inspectedConstantsCaptured=SUCCEEDED(inspectedConstantsHr);
                if(!inspectedConstantsCaptured)inspectedConstants.clear();}
            inspectedBooleansHr=position_probe_detail::booleans(device,inspectedBooleans.data());
            inspectedBooleansCaptured=SUCCEEDED(inspectedBooleansHr);
        }catch(...) {inspectedConstants.clear();inspectedConstantsCaptured=inspectedBooleansCaptured=false;
            inspectedConstantsHr=inspectedBooleansHr=E_FAIL;}
    }

    void before(IDirect3DDevice9* device,IDirect3DVertexShader9* original,
                IDirect3DVertexShader9* clone,UINT slot,const hudp0::Matrix& rows,
                const D3DCAPS9& caps) noexcept {
        originalWords.clear();constants.clear();booleans.fill(FALSE);
        selected=rows;bound={};originalShader=reinterpret_cast<uintptr_t>(original);
        cloneShader=reinterpret_cast<uintptr_t>(clone);constantBase=slot;
        originalCaptured=boolsCaptured=boundObserved=shaderMatched=constantsMatched=false;
        originalHr=boundHr=E_FAIL;
        try {
            const UINT count=caps.MaxVertexShaderConst>256?256:caps.MaxVertexShaderConst;
            if(!device||!original||!clone||count<4||slot>count-4)return;
            originalHr=S_OK;
            UINT bytes=0;
            HRESULT wordsHr=position_probe_detail::function(original,nullptr,&bytes);
            if(SUCCEEDED(wordsHr)) {
                if(bytes<8||bytes%sizeof(hudp0::Word)||bytes>4096*sizeof(hudp0::Word))wordsHr=E_FAIL;
                else {
                    originalWords.resize(bytes/sizeof(hudp0::Word));UINT actual=bytes;
                    wordsHr=position_probe_detail::function(original,originalWords.data(),&actual);
                    if(SUCCEEDED(wordsHr)&&actual!=bytes)wordsHr=E_FAIL;
                }
            }
            position_probe_detail::firstFailure(originalHr,wordsHr);
            constants.resize(count);
            const HRESULT constantsHr=position_probe_detail::constants(device,0,constants[0].data(),count);
            position_probe_detail::firstFailure(originalHr,constantsHr);
            originalCaptured=SUCCEEDED(wordsHr)&&SUCCEEDED(constantsHr);
            const HRESULT boolHr=position_probe_detail::booleans(device,booleans.data());
            boolsCaptured=SUCCEEDED(boolHr);
            position_probe_detail::firstFailure(originalHr,boolHr);
        }catch(...) {originalCaptured=false;originalHr=E_FAIL;}
    }

    void afterBinding(IDirect3DDevice9* device) noexcept {
        bound={};boundObserved=shaderMatched=constantsMatched=false;boundHr=E_FAIL;
        IDirect3DVertexShader9* observed=nullptr;
        try {
            if(!device||!cloneShader||constantBase>252)return;
            HRESULT shaderHr=position_probe_detail::shader(device,&observed);
            if(SUCCEEDED(shaderHr)&&!observed)shaderHr=E_FAIL;
            shaderMatched=SUCCEEDED(shaderHr)&&reinterpret_cast<uintptr_t>(observed)==cloneShader;
            const HRESULT constantsHr=position_probe_detail::constants(device,constantBase,bound[0].data(),4);
            constantsMatched=SUCCEEDED(constantsHr)&&std::memcmp(bound.data(),selected.data(),sizeof(bound))==0;
            boundHr=S_OK;
            position_probe_detail::firstFailure(boundHr,shaderHr);
            position_probe_detail::firstFailure(boundHr,constantsHr);
            const HRESULT releaseHr=position_probe_detail::safeRelease(observed);
            position_probe_detail::firstFailure(boundHr,releaseHr);
            boundObserved=SUCCEEDED(shaderHr)&&SUCCEEDED(constantsHr)&&SUCCEEDED(releaseHr);
        }catch(...) {
            position_probe_detail::safeRelease(observed);
            boundObserved=false;boundHr=E_FAIL;
        }
    }
};
} // namespace hudapply
