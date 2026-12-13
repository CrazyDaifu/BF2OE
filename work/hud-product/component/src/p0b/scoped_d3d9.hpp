// Include ONLY in the isolated D3D9 test / explicitly admitted HUD draw scope.
// No hooks, injection, global device proxy, shader cache, or disk modifications.
#pragma once
#include "position_authority.hpp"
#include <d3d9.h>
namespace hudp0 {
struct DrawResult {
    HRESULT draw = E_FAIL, restore = S_OK;
    bool applied = false, alreadyCanonical = false;
    std::string reason;
};
inline bool standardDeclaration(IDirect3DDevice9* device) {
    IDirect3DVertexDeclaration9* declaration=nullptr;
    if(FAILED(device->GetVertexDeclaration(&declaration)) || !declaration)return false;
    D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH+1]{}; UINT count=MAXD3DDECLLENGTH+1;
    HRESULT hr=declaration->GetDeclaration(elements,&count); declaration->Release();
    const D3DVERTEXELEMENT9 expected[]={
        {0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},
        {0,12,D3DDECLTYPE_FLOAT4,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_COLOR,0},
        {0,28,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,0},
        {0,36,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,1},D3DDECL_END()};
    if(FAILED(hr) || count!=5 || std::memcmp(elements,expected,sizeof(expected)))return false;
    IDirect3DVertexBuffer9* vb=nullptr; UINT offset=0,stride=0;
    hr=device->GetStreamSource(0,&vb,&offset,&stride);
    bool ok=SUCCEEDED(hr) && vb && stride==44; if(vb)vb->Release(); return ok;
}
// Caller invokes this *after* its final Effect::CommitChanges and renderer flush,
// instead of exactly ONE already-authorized ordinary HUD DrawPrimitive.
// The caller must not globally change 800-layout/projection first: rejection must
// really leave this draw's original state/geometry intact. No game integration here.
inline DrawResult drawScoped(IDirect3DDevice9* device, D3DPRIMITIVETYPE primitive,
                             UINT start, UINT count, const Contract& contract) {
    DrawResult out; IDirect3DVertexShader9* original=nullptr; IDirect3DVertexShader9* clone=nullptr;
    bool shaderTouched=false, constantsTouched=false; int slot=-1; Vec4 saved{};
    auto restore=[&]() {
        HRESULT a=S_OK,b=S_OK;
        if(constantsTouched)a=device->SetVertexShaderConstantF(slot,saved.data(),1);
        if(shaderTouched)b=device->SetVertexShader(original);
        out.restore=FAILED(a)?a:b;
        constantsTouched=shaderTouched=false;
    };
    try {
        if(!device || primitive!=D3DPT_TRIANGLELIST || !count)throw Error("nonordinary_draw");
        // Required state getters below decide availability, including on a
        // translation layer that retains PUREDEVICE creation metadata.
        D3DCAPS9 hardware{};
        if(FAILED(device->GetDeviceCaps(&hardware)) || hardware.VertexShaderVersion<D3DVS_VERSION(3,0))throw Error("unsupported_device_caps");
        if(!standardDeclaration(device))throw Error("not_standard_float3_stride44_declaration");
        if(FAILED(device->GetVertexShader(&original)) || !original)throw Error("no_readable_live_vertex_shader");
        UINT bytes=0;
        if(FAILED(original->GetFunction(nullptr,&bytes)) || bytes<8 || bytes%4 || bytes>65536*4)throw Error("bad_live_shader_size");
        std::vector<Word> words(bytes/4); UINT got=bytes;
        if(FAILED(original->GetFunction(words.data(),&got)) || got!=bytes)throw Error("live_shader_read_failed");
        Caps caps; caps.constants=hardware.MaxVertexShaderConst; caps.temps=32; caps.slots=hardware.MaxVertexShader30InstructionSlots;
        // P0 conservatively caps addressable float constants to 256.
        if(caps.constants>256)caps.constants=256;
        if(caps.slots>32768)caps.slots=32768;
        inspect(words,caps); // Reject unsupported bytecode before device constant query.
        std::vector<Vec4> constants(caps.constants);
        if(FAILED(device->GetVertexShaderConstantF(0,constants[0].data(),caps.constants)))throw Error("constant_snapshot_failed");
        std::array<int,16> booleans{};
        std::array<BOOL,16> rawBooleans{};
        Program program=inspect(words,caps); bool needsBool=false;
        for(bool used:program.booleans)needsBool=needsBool||used;
        if(needsBool && FAILED(device->GetVertexShaderConstantB(0,rawBooleans.data(),16)))throw Error("boolean_snapshot_failed");
        for(unsigned i=0;i<16;++i)booleans[i]=rawBooleans[i]?1:0;
        Result r=rewrite(words,constants,contract,caps,needsBool?&booleans:nullptr); out.alreadyCanonical=r.alreadyCanonical;
        if(!r.alreadyCanonical) {
            HRESULT hr=device->CreateVertexShader(reinterpret_cast<const DWORD*>(r.words.data()),&clone);
            if(FAILED(hr) || !clone)throw Error("device_rejected_rewritten_shader");
            slot=r.constantSlot; saved=constants[slot];
            // Mark before calls: even a failed setter is not assumed to have preserved state.
            shaderTouched=true;
            if(FAILED(device->SetVertexShader(clone)))throw Error("bind_clone_failed");
            constantsTouched=true;
            if(FAILED(device->SetVertexShaderConstantF(slot,contract.target[0].data(),1)))throw Error("bind_authority_constant_failed");
            out.applied=true;
        }
        out.draw=device->DrawPrimitive(primitive,start,count);
        restore();
        out.reason=FAILED(out.draw)?"draw_failed":FAILED(out.restore)?"state_restore_failed":"ok";
    } catch(const Error& e) {
        out.reason=e.what(); restore();
        // A setup failure may use legacy once, but never repeat a draw that ran.
        if(device && SUCCEEDED(out.restore))out.draw=device->DrawPrimitive(primitive,start,count);
    }
    if(clone)clone->Release();
    if(original)original->Release();
    return out;
}
} // namespace hudp0
