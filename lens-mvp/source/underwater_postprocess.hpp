#pragma once

#include <d3d9.h>
#include "lens_core.hpp"
#include "SwimPostProcessPolicy.h"
#include "SwimSurfaceDropsPolicy.h"
#include "underwater_shader.hpp"
#include "wet_lens_deposits.hpp"

namespace bf2oe_underwater {
struct Context {
    lens::Ref<IDirect3DTexture9> texture;
    lens::Ref<IDirect3DTexture9> depositsTexture;
    lens::Ref<IDirect3DSurface9> surface;
    lens::Ref<IDirect3DPixelShader9> shader;
    SwimPostProcessPolicy::State transition{};
    SwimSurfaceDropsPolicy::State drops{};
    UINT width=0,height=0;
    D3DFORMAT format=D3DFMT_UNKNOWN;
    DWORD lastSample=0,phaseStart=0,lastFailure=0;
    float breathProgress=0.f;
    bool sampled=false,restoreFailed=false,waitingToRetry=false;
    bool triedDeposits=false;
    std::uint64_t frame=~std::uint64_t(0);

    void clear_transition() {
        transition={};
        drops={};
        breathProgress=0.f;
        sampled=false;
        frame=~std::uint64_t(0);
    }

    void reset() {
        surface.reset();texture.reset();shader.reset();
        depositsTexture.reset();triedDeposits=false;
        width=height=0;format=D3DFMT_UNKNOWN;
        clear_transition();
        restoreFailed=waitingToRetry=false;
    }

    bool prepare(IDirect3DDevice9* device,UINT w,UINT h,D3DFORMAT f) {
        if(w==width&&h==height&&f==format&&surface.p&&shader.p)return true;
        surface.reset();texture.reset();
        if(!shader.p&&FAILED(device->CreatePixelShader(
            reinterpret_cast<const DWORD*>(kUnderwaterPixelShader),shader.out())))return false;
        if(FAILED(device->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,f,D3DPOOL_DEFAULT,
                                       texture.out(),nullptr))||!texture.p||
           FAILED(texture.p->GetSurfaceLevel(0,surface.out()))||!surface.p)return false;
        width=w;height=h;format=f;
        return true;
    }

    bool prepareDeposits(IDirect3DDevice9* device) {
        if(triedDeposits)return depositsTexture.p!=nullptr;
        triedDeposits=true;
        constexpr UINT size=deposits::Size;
        lens::Ref<IDirect3DTexture9> staging;
        if(FAILED(device->CreateTexture(size,size,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,
                                       staging.out(),nullptr))||!staging.p)return false;
        D3DLOCKED_RECT locked{};
        if(FAILED(staging.p->LockRect(0,&locked,nullptr,0)))return false;
        const bool valid=locked.pBits&&locked.Pitch>=INT(size*sizeof(deposits::Pixel));
        if(valid)deposits::fill(locked.pBits,unsigned(locked.Pitch));
        if(FAILED(staging.p->UnlockRect(0))||!valid)return false;
        if(FAILED(device->CreateTexture(size,size,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,
                                       depositsTexture.out(),nullptr))||!depositsTexture.p||
           FAILED(device->UpdateTexture(staging.p,depositsTexture.p)))depositsTexture.reset();
        return depositsTexture.p!=nullptr;
    }
};

struct Result {
    HRESULT hr;
    bool restored;
};

inline Result draw(IDirect3DDevice9* device,Context& context,IDirect3DSurface9* color,
                   const D3DSURFACE_DESC& desc,const D3DVIEWPORT9& viewport,
                   float strength,float phase,const SwimSurfaceDropsPolicy::Output& drops={},
                   float surfaceStrength=0.f,float breathProgress=0.f) {
    const UINT width=viewport.Width,height=viewport.Height;
    const bool entire=!viewport.X&&!viewport.Y&&width==desc.Width&&height==desc.Height;
    if(width<64||height<64||width>desc.Width||height>desc.Height||
       viewport.X>desc.Width-width||viewport.Y>desc.Height-height||
       (desc.Format!=D3DFMT_X8R8G8B8&&desc.Format!=D3DFMT_A8R8G8B8)||
       (!entire&&desc.MultiSampleType!=D3DMULTISAMPLE_NONE))return {D3DERR_NOTAVAILABLE,true};
    if(!context.prepare(device,width,height,desc.Format))return {D3DERR_NOTAVAILABLE,true};
    const bool useDeposits=drops.strength>0.f&&context.prepareDeposits(device);

    const RECT region={LONG(viewport.X),LONG(viewport.Y),
                       LONG(viewport.X+width),LONG(viewport.Y+height)};
    HRESULT hr=device->StretchRect(color,entire?nullptr:&region,context.surface.p,nullptr,D3DTEXF_NONE);
    if(FAILED(hr))return {hr,true};

    lens::Ref<IDirect3DStateBlock9> state;
    lens::Ref<IDirect3DVertexBuffer9> stream;
    lens::Ref<IDirect3DVertexDeclaration9> declaration;
    UINT streamOffset=0,streamStride=0,streamFrequency=1;
    if(FAILED(hr=device->GetStreamSource(0,stream.out(),&streamOffset,&streamStride))||
       FAILED(hr=device->GetStreamSourceFreq(0,&streamFrequency))||
       FAILED(hr=device->GetVertexDeclaration(declaration.out()))||
       FAILED(hr=device->CreateStateBlock(D3DSBT_ALL,state.out()))||
       !state.p||FAILED(hr=state.p->Capture()))return {FAILED(hr)?hr:D3DERR_NOTAVAILABLE,true};

    const auto check=[&](HRESULT value){
        if(FAILED(value)&&SUCCEEDED(hr))hr=value;
        return SUCCEEDED(value);
    };
    const float screenLeft=float(viewport.X)-.5f,screenTop=float(viewport.Y)-.5f;
    const float screenRight=screenLeft+float(width),screenBottom=screenTop+float(height);
    struct Vertex {float x,y,z,rhw,u,v;};
    const Vertex quad[]={{screenLeft,screenTop,0,1,0,0},{screenRight,screenTop,0,1,1,0},
                         {screenLeft,screenBottom,0,1,0,1},{screenRight,screenBottom,0,1,1,1}};
    const float constants[]={1.f/float(width),1.f/float(height),strength,phase,
                             drops.strength,drops.progress,drops.seed,surfaceStrength,
                             breathProgress,useDeposits?1.f:0.f,0.f,0.f};
    const bool depositSamplerReady=!useDeposits||
        (check(device->SetTexture(1,context.depositsTexture.p))&&
         check(device->SetSamplerState(1,D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP))&&
         check(device->SetSamplerState(1,D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP))&&
         check(device->SetSamplerState(1,D3DSAMP_MINFILTER,D3DTEXF_LINEAR))&&
         check(device->SetSamplerState(1,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR))&&
         check(device->SetSamplerState(1,D3DSAMP_MIPFILTER,D3DTEXF_NONE))&&
         check(device->SetSamplerState(1,D3DSAMP_SRGBTEXTURE,FALSE)));
    const bool ready=depositSamplerReady&&check(device->SetVertexShader(nullptr))&&
        check(device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1))&&
        check(device->SetStreamSourceFreq(0,1))&&
        check(device->SetPixelShader(context.shader.p))&&
        check(device->SetPixelShaderConstantF(0,constants,3))&&
        check(device->SetTexture(0,context.texture.p))&&
        check(device->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_ZENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_STENCILENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_FOGENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID))&&
        check(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE))&&
        check(device->SetRenderState(D3DRS_CLIPPLANEENABLE,0))&&
        check(device->SetRenderState(D3DRS_WRAP0,0))&&
        check(device->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE))&&
        check(device->SetRenderState(D3DRS_COLORWRITEENABLE,
            D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE))&&
        check(device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP))&&
        check(device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP))&&
        check(device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR))&&
        check(device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR))&&
        check(device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE))&&
        check(device->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE));
    if(ready)check(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex)));

    bool restored=check(state.p->Apply());
    // This state block can leave the water quad declaration bound if the original slot was empty.
    if(!declaration.p&&!check(device->SetVertexDeclaration(nullptr)))restored=false;
    if(!check(device->SetStreamSource(0,stream.p,streamOffset,streamStride)))restored=false;
    if(!check(device->SetStreamSourceFreq(0,streamFrequency)))restored=false;
    return {hr,restored};
}
}
