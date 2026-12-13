#pragma once
#include <array>
#include <cstdint>
#include "coverage.hpp"
#include "glass_bounds_shader.hpp"

namespace gpu_summary {
using GlassKey=std::array<std::uint32_t,37>;
struct GlassBounds {
    struct Target {
        coverage::Ref<IDirect3DTexture9> texture;
        coverage::Ref<IDirect3DSurface9> surface;
        bool prepare(IDirect3DDevice9* d,UINT w=1,UINT h=1){
            if(surface.p)return true;
            return SUCCEEDED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A32B32G32R32F,
                D3DPOOL_DEFAULT,texture.out(),nullptr))&&SUCCEEDED(texture.p->GetSurfaceLevel(0,surface.out()));
        }
        void reset(){surface.reset();texture.reset();}
    } blocks,box;
    struct SizeHint {GlassKey key{};unsigned level=0;Target size;};
    SizeHint hints[2];
    unsigned next=0;
    coverage::Ref<IDirect3DPixelShader9> shader;
    void forget(){for(auto& h:hints)h.level=0;next=0;}
    void reset(){forget();for(auto& h:hints)h.size.reset();blocks.reset();box.reset();}
    bool prepareShader(IDirect3DDevice9* d){
        return shader.p||(d&&SUCCEEDED(d->CreatePixelShader(reinterpret_cast<const DWORD*>(GlassBoundsPS),shader.out())));
    }

    // Inside the row reduction state block. A failed draw leaves the original
    // row texture available for the same-frame CPU selector.
    bool reduce(IDirect3DDevice9* d,IDirect3DTexture9* rows,UINT w,UINT h,UINT limit,
                const GlassKey& key,unsigned level,bool allowPrior,bool remember){
        if(!level||h>4096||!limit)return false;
        SizeHint* hint=nullptr;
        for(auto& item:hints)if(item.level==level&&item.key==key)hint=&item;
        const bool known=hint!=nullptr;
        if(!known)hint=&hints[next];
        const UINT groups=(h+31)/32;
        if(!blocks.prepare(d,2,groups)||!box.prepare(d)||(remember&&!hint->size.prepare(d)))return false;
        if(!prepareShader(d)||FAILED(d->SetPixelShader(shader.p)))return false;
        for(auto s:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER})
            if(FAILED(d->SetSamplerState(1,s,D3DTEXF_POINT)))return false;
        if(FAILED(d->SetSamplerState(1,D3DSAMP_MIPFILTER,D3DTEXF_NONE))||
           FAILED(d->SetSamplerState(1,D3DSAMP_SRGBTEXTURE,FALSE)))return false;
        auto pass=[&](Target& target,UINT width,UINT height,IDirect3DTexture9* source,
                      float mode,IDirect3DTexture9* prior=nullptr){
            const D3DVIEWPORT9 vp{0,0,width,height,0,1};
            const float c[]={float(w),float(h),float(limit),mode};
            struct Vertex {float x,y,z,w,u,v;};
            const float r=width-.5f,b=height-.5f;
            const Vertex q[]={{-.5f,-.5f,0,1,0,0},{r,-.5f,0,1,1,0},{-.5f,b,0,1,0,1},{r,b,0,1,1,1}};
            return SUCCEEDED(d->SetTexture(0,nullptr))&&SUCCEEDED(d->SetTexture(1,nullptr))&&
                SUCCEEDED(d->SetRenderTarget(0,target.surface.p))&&SUCCEEDED(d->SetViewport(&vp))&&
                SUCCEEDED(d->SetTexture(0,source))&&SUCCEEDED(d->SetTexture(1,prior))&&
                SUCCEEDED(d->SetPixelShaderConstantF(0,c,1))&&
                SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Vertex)));
        };
        const bool reuse=remember&&known&&allowPrior;
        if(!pass(blocks,2,groups,rows,0)||
           !pass(box,1,1,blocks.texture.p,reuse?2.f:1.f,reuse?hint->size.texture.p:nullptr))return false;
        if(!remember)return true;
        // Discard preserves the old size on a miss only for the exact same key.
        hint->level=0;
        if(!pass(hint->size,1,1,blocks.texture.p,known?3.f:4.f))return false;
        hint->key=key;hint->level=level;
        if(!known)next^=1;
        return true;
    }
};
}
