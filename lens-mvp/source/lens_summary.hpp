#pragma once
#include "aperture_summary_shader.hpp"
#include "gpu_aperture.hpp"
#include "scene_receipt.hpp"

namespace bf2oe_model {
// One outstanding manual F6 sample. The render path never waits for a query.
// A pending result belongs to one selection in one interval and cannot feed lens selection.
struct Summary {
    bf2oe_aperture::Plane lines;
    coverage::Ref<IDirect3DSurface9> output;
    coverage::Ref<IDirect3DPixelShader9> shader;
    coverage::Ref<IDirect3DQuery9> event;
    uint64_t serial=0,next=0;
    UINT height=0;
    unsigned selection=0;
    bool unavailable=false;
    void reset(){
        lines.reset();output.reset();shader.reset();event.reset();
        height=0;serial=next=0;selection=0;unavailable=false;
    }
    bool prepare(IDirect3DDevice9* d,UINT h){
        if(height==h)return !unavailable;
        reset();height=h;
        unavailable=FAILED(d->CreateQuery(D3DQUERYTYPE_EVENT,event.out()))||
            FAILED(d->CreateRenderTarget(2,1,D3DFMT_A32B32G32R32F,D3DMULTISAMPLE_NONE,0,TRUE,output.out(),nullptr))||
            FAILED(lines.init(d,1,h,D3DFMT_A32B32G32R32F))||
            FAILED(d->CreatePixelShader(reinterpret_cast<const DWORD*>(AperturesummaryPS),shader.out()));
        return !unavailable;
    }
    void poll(bf2oe_scene::LensEvidence* dest){
        if(!serial)return;
        if(!dest){reset();return;}
        const auto hr=event.p->GetData(nullptr,0,0);
        if(hr==S_FALSE)return;
        if(dest->selection!=selection){serial=0;return;}
        D3DLOCKED_RECT mapped{};
        const auto lock=hr==S_OK?output.p->LockRect(&mapped,nullptr,D3DLOCK_READONLY|D3DLOCK_DONOTWAIT):hr;
        if(lock==D3DERR_WASSTILLDRAWING)return;
        serial=0;
        if(lock!=S_OK){dest->summary="unavailable";unavailable=true;return;}
        float v[8];std::memcpy(v,mapped.pBits,sizeof v);
        dest->summary="invalid_data";
        if(FAILED(output.p->UnlockRect()))return;
        for(float n:v)if(!(n>=0&&n<=16777216.f))return;
        for(int i=0;i<4;++i)dest->box[i]=unsigned(v[i]);
        dest->pixels=unsigned(v[4]);dest->channel=unsigned(v[6]);
        dest->summary=v[5]==2?"over_limit":dest->pixels?"valid":"empty";
        dest->valid=true;
    }
    // False indicates failed device-state restoration, never a rejected lens.
    bool issue(IDirect3DDevice9* d,IDirect3DTexture9* mask,IDirect3DTexture9* bounds,
               IDirect3DTexture9* winner,bool rows,UINT w,UINT h,UINT limit,uint64_t id,bf2oe_scene::LensEvidence& out){
        if(serial||id<next)return true;
        out.summary="unavailable";
        if(!w||!h||w>8192||h>8192||!prepare(d,h))return true;
        next=id+6;
        coverage::Ref<IDirect3DSurface9> rt;
        coverage::Ref<IDirect3DVertexDeclaration9> decl;
        coverage::Ref<IDirect3DStateBlock9> state;
        D3DVIEWPORT9 vp{};RECT sc{};D3DCAPS9 caps{};D3DSURFACE_DESC target{};
        if(FAILED(d->GetDeviceCaps(&caps))||!caps.NumSimultaneousRTs)return true;
        for(UINT i=1;i<caps.NumSimultaneousRTs&&i<4;++i){
            coverage::Ref<IDirect3DSurface9> extra;
            if(d->GetRenderTarget(i,extra.out())!=D3DERR_NOTFOUND)return true;
        }
        if(FAILED(d->GetRenderTarget(0,rt.out()))||!rt.p||
           FAILED(rt.p->GetDesc(&target))||target.MultiSampleType!=D3DMULTISAMPLE_NONE||FAILED(d->GetViewport(&vp))||
           FAILED(d->GetScissorRect(&sc))||FAILED(d->GetVertexDeclaration(decl.out()))||
           FAILED(d->CreateStateBlock(D3DSBT_ALL,state.out())))return true;
        auto render=[&]()->HRESULT{
#define LENS_STATS(call) do{HRESULT x_=(call);if(FAILED(x_))return x_;}while(0)
            LENS_STATS(d->SetVertexShader(nullptr));
            LENS_STATS(d->SetFVF(D3DFVF_XYZRHW));
            LENS_STATS(d->SetStreamSourceFreq(0,1));
            for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_ALPHATESTENABLE,
                  D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,
                  D3DRS_DITHERENABLE,D3DRS_CLIPPLANEENABLE})LENS_STATS(d->SetRenderState(s,0));
            LENS_STATS(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));
            LENS_STATS(d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID));
            LENS_STATS(d->SetRenderState(D3DRS_COLORWRITEENABLE,15));
            LENS_STATS(d->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffffu));
            for(UINT i=0;i<3;++i){
                LENS_STATS(d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_POINT));
                LENS_STATS(d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_POINT));
                LENS_STATS(d->SetSamplerState(i,D3DSAMP_MIPFILTER,D3DTEXF_NONE));
                LENS_STATS(d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,FALSE));
            }
            LENS_STATS(d->SetPixelShader(shader.p));
            LENS_STATS(d->SetTexture(1,bounds));
            LENS_STATS(d->SetTexture(2,winner?winner:bounds));
            for(int pass=0;pass<2;++pass){
                LENS_STATS(d->SetRenderTarget(0,pass?output.p:lines.rt.p));
                LENS_STATS(d->SetTexture(0,pass?lines.tex.p:mask));
                const float params[]={float(w),float(h),float(limit),float(pass),float(rows),winner?1.f:0.f,0,0};
                LENS_STATS(d->SetPixelShaderConstantF(0,params,2));
                const float x=pass?1.5f:.5f,y=pass?.5f:h-.5f;
                const float q[]={-.5f,-.5f,0,1,x,-.5f,0,1,-.5f,y,0,1,x,y,0,1};
                LENS_STATS(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,4*sizeof(float)));
            }
            return event.p->Issue(D3DISSUE_END);
#undef LENS_STATS
        };
        const auto hr=render();
        HRESULT restore=S_OK;
        auto keep=[&](HRESULT x){if(FAILED(x))restore=x;};
        keep(d->SetRenderTarget(0,rt.p));keep(state.p->Apply());
        if(!decl.p)keep(d->SetVertexDeclaration(nullptr));
        keep(d->SetViewport(&vp));keep(d->SetScissorRect(&sc));
        if(hr==S_OK){serial=id;selection=out.selection;out.summary="pending";}
        else unavailable=true;
        return SUCCEEDED(restore);
    }
};
}
