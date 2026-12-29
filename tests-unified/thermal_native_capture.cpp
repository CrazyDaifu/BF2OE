#include "world_thermal_mask.hpp"
#include "test_heat_vs.hpp"
#include "test_heat_ps2.hpp"
#include "test_heat_ps2x.hpp"
#include "test_heat_depth.hpp"
#include <cstdio>

namespace {
using namespace bf2oe_world_heat;
#define CHECK(test) do { if (!(test)) return __LINE__; } while (false)

int capture(IDirect3D9* api, HWND window, D3DMULTISAMPLE_TYPE samples, FILE* report) {
    constexpr UINT width=64,height=32;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.hDeviceWindow=window;
    pp.BackBufferWidth=width;pp.BackBufferHeight=height;pp.BackBufferFormat=D3DFMT_A8R8G8B8;
    pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D24S8;pp.MultiSampleType=samples;
    Ref<IDirect3DDevice9> d;
    CHECK(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,d.out())==S_OK);
    Ref<IDirect3DSurface9> target,depth,cpu,other;
    CHECK(d.p->GetRenderTarget(0,target.out())==S_OK&&d.p->GetDepthStencilSurface(depth.out())==S_OK);
    CHECK(d.p->CreateOffscreenPlainSurface(width,height,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,cpu.out(),nullptr)==S_OK);
    CHECK(d.p->CreateRenderTarget(width,height,D3DFMT_A8R8G8B8,samples,0,FALSE,other.out(),nullptr)==S_OK);
    Ref<IDirect3DVertexShader9> vs;
    CHECK(d.p->CreateVertexShader(reinterpret_cast<const DWORD*>(TestHeatVS),vs.out())==S_OK);
    D3DVERTEXELEMENT9 elements[]={
        {0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},
        {0,12,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,0},
        D3DDECL_END()
    };
    Ref<IDirect3DVertexDeclaration9> declaration;
    CHECK(d.p->CreateVertexDeclaration(elements,declaration.out())==S_OK);
    struct Vertex {float x,y,z,u,v;};
    const Vertex vertices[]={{-1,1,.5f,0,0},{1,1,.5f,1,0},{-1,-1,.5f,0,1},{1,-1,.5f,1,1}};
    const WORD indices[]={0,1,2,2,1,3};
    Ref<IDirect3DVertexBuffer9> vb;
    Ref<IDirect3DIndexBuffer9> ib;
    CHECK(d.p->CreateVertexBuffer(sizeof(vertices),0,0,D3DPOOL_MANAGED,vb.out(),nullptr)==S_OK);
    CHECK(d.p->CreateIndexBuffer(sizeof(indices),0,D3DFMT_INDEX16,D3DPOOL_MANAGED,ib.out(),nullptr)==S_OK);
    void* writable=nullptr;
    CHECK(vb.p->Lock(0,0,&writable,0)==S_OK);
    memcpy(writable,vertices,sizeof(vertices));
    CHECK(vb.p->Unlock()==S_OK&&ib.p->Lock(0,0,&writable,0)==S_OK);
    memcpy(writable,indices,sizeof(indices));
    CHECK(ib.p->Unlock()==S_OK);
    CHECK(d.p->SetVertexShader(vs.p)==S_OK&&d.p->SetVertexDeclaration(declaration.p)==S_OK&&
          d.p->SetStreamSource(0,vb.p,0,sizeof(Vertex))==S_OK&&d.p->SetIndices(ib.p)==S_OK);
    const D3DVIEWPORT9 viewport{0,0,width,height,0,1};
    const D3DRECT occluder{48,0,56,32};
    const Source sources[]{Source::Soldier,Source::WornGear,Source::Vehicle};
    const RECT regions[]={{0,0,64,32},{0,10,64,32},{0,0,64,21}};
    const BYTE* programs[]{TestHeatPS2,TestHeatPS2x,TestHeatDepth};
    Capture heat;
    auto state=[&](D3DRENDERSTATETYPE type,DWORD value){return d.p->SetRenderState(type,value)==S_OK;};
    for(unsigned cold:{0u,128u})for(unsigned profile=0;profile<3;++profile){
        Ref<IDirect3DPixelShader9> ps;
        const float vertexDepth[4]{profile==2?.25f:0.f,0,0,0};
        CHECK(d.p->CreatePixelShader(reinterpret_cast<const DWORD*>(programs[profile]),ps.out())==S_OK&&
              d.p->SetPixelShader(ps.p)==S_OK&&d.p->SetVertexShaderConstantF(0,vertexDepth,1)==S_OK);
        heat.begin_frame();
        CHECK(d.p->SetViewport(&viewport)==S_OK&&state(D3DRS_SCISSORTESTENABLE,FALSE)&&
              d.p->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,.5f,0)==S_OK&&
              d.p->Clear(1,&occluder,D3DCLEAR_ZBUFFER,0,.25f,0)==S_OK&&d.p->BeginScene()==S_OK);
        CHECK(state(D3DRS_CULLMODE,D3DCULL_NONE)&&state(D3DRS_ZENABLE,D3DZB_TRUE)&&
              state(D3DRS_ZFUNC,D3DCMP_LESSEQUAL)&&state(D3DRS_ZWRITEENABLE,TRUE)&&
              state(D3DRS_COLORWRITEENABLE,15)&&state(D3DRS_ALPHABLENDENABLE,FALSE)&&
              state(D3DRS_ALPHATESTENABLE,TRUE)&&state(D3DRS_ALPHAFUNC,D3DCMP_GREATER)&&
              state(D3DRS_ALPHAREF,127)&&state(D3DRS_SCISSORTESTENABLE,TRUE));
        if(profile==2){
            // Compose a real translucent-fire replay before solid coverage.
            CHECK(d.p->SetScissorRect(&regions[0])==S_OK&&state(D3DRS_ZWRITEENABLE,FALSE)&&
                  state(D3DRS_ALPHABLENDENABLE,TRUE)&&state(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA)&&
                  state(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA));
            const auto fire=heat.paint_fire(d.p,D3DPT_TRIANGLELIST,0,1);
            if(!fire.restored||fire.hr!=S_OK)fprintf(report,"native heat fire rejected: %s hr=%08lx\n",fire.stage,fire.hr);
            CHECK(fire.restored&&fire.hr==S_OK);
            CHECK(state(D3DRS_ZWRITEENABLE,TRUE)&&state(D3DRS_ALPHABLENDENABLE,FALSE));
        }
        const coverage::DrawArgs draw{D3DPT_TRIANGLELIST,0,0,4,0,2};
        for(unsigned i=0;i<3;++i){
            CHECK(d.p->SetScissorRect(&regions[i])==S_OK);
            const auto queued=heat.record(d.p,draw,sources[i],i==2?0:cold);
            CHECK(queued.hr==S_OK);
        }
        CHECK(heat.record(d.p,draw,Source::Vehicle).hr==S_OK);
        // A distinct current state verifies that replay both applies and restores the native state.
        CHECK(state(D3DRS_BLENDFACTOR,0x12345678)&&d.p->SetPixelShader(nullptr)==S_OK&&state(D3DRS_ALPHATESTENABLE,FALSE)&&
              state(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_GREEN));
        const auto replay=heat.before_world_clear(d.p);
        if(!replay.ready)fprintf(report,"thermal replay rejected: %s hr=%08lx\n",replay.stage,replay.hr);
        CHECK(replay.restored&&replay.ready&&replay.hr==S_OK);
        Ref<IDirect3DPixelShader9> current;
        Ref<IDirect3DSurface9> currentDepth,surface;
        DWORD value=~0u;
        CHECK(d.p->GetRenderState(D3DRS_BLENDFACTOR,&value)==S_OK&&value==0x12345678&&
              d.p->GetPixelShader(current.out())==S_OK&&!current.p&&
              d.p->GetDepthStencilSurface(currentDepth.out())==S_OK&&currentDepth.p==depth.p&&
              d.p->GetRenderState(D3DRS_COLORWRITEENABLE,&value)==S_OK&&value==D3DCOLORWRITEENABLE_GREEN);
        const char* why=nullptr;
        CHECK(!heat.texture(other.p,viewport,why)&&why);
        auto* mask=heat.texture(target.p,viewport,why);
        CHECK(mask&&!why&&mask->GetSurfaceLevel(0,surface.out())==S_OK&&d.p->EndScene()==S_OK&&
              d.p->GetRenderTargetData(surface.p,cpu.p)==S_OK);
        D3DLOCKED_RECT result{};
        CHECK(cpu.p->LockRect(&result,nullptr,D3DLOCK_READONLY)==S_OK);
        auto pixel=[&](UINT x,UINT y){return reinterpret_cast<const DWORD*>(
            static_cast<const BYTE*>(result.pBits)+result.Pitch*y)[x];};
        const DWORD fireGreen=profile==2?0x0000f500u:0u;
        const DWORD soldier=cold?0x00620000u:0,kit=cold?0x52u:0;
        const bool pixels=pixel(12,16)==ColdColor&&pixel(51,16)==ColdColor&&
            pixel(40,6)==(0x000000a3u|fireGreen|soldier)&&pixel(40,15)==(soldier|kit)&&pixel(40,26)==(0xba000000u|soldier|kit);
        CHECK(cpu.p->UnlockRect()==S_OK&&pixels);
        fprintf(report,"native heat samples=%u profile=%u cold=%u alpha/depth/channel/state PASS\n",unsigned(samples),profile,cold);
    }
    return 0;
}
}

int thermal_native_capture(IDirect3D9* api, HWND window, FILE* report) {
    SoldierCooling cooling;
    SoldierSample s{1234,7,true};
    CHECK(cooling.cold(s,5)==255);
    s.down=false;CHECK(cooling.cold(s,10)==0);
    s.down=true;CHECK(cooling.cold(s,20)==0&&cooling.cold(s,620)==128);
    CHECK(cooling.cold(s,620)==128&&cooling.cold(s,1220)==255);
    s.down=false;CHECK(cooling.cold(s,1221)==0);
    CHECK(cooling.cold({1234,8,true},1222)==255&&cooling.cold({1234,7,true},2000)==255);
    CHECK(cooling.cold(s,0xfffffff0u)==0);
    s.down=true;CHECK(cooling.cold(s,0xfffffff5u)==0&&cooling.cold(s,589)==128);
    CHECK(output_within_budget(3840,2160,D3DMULTISAMPLE_4_SAMPLES));
    CHECK(!output_within_budget(3840,2160,D3DMULTISAMPLE_8_SAMPLES));
    CHECK(!output_within_budget(~0u,~0u,D3DMULTISAMPLE_NONE));
    for(auto samples:{D3DMULTISAMPLE_NONE,D3DMULTISAMPLE_4_SAMPLES}){
        if(samples!=D3DMULTISAMPLE_NONE&&
           (FAILED(api->CheckDeviceMultiSampleType(0,D3DDEVTYPE_HAL,D3DFMT_A8R8G8B8,TRUE,samples,nullptr))||
            FAILED(api->CheckDeviceMultiSampleType(0,D3DDEVTYPE_HAL,D3DFMT_D24S8,TRUE,samples,nullptr)))){
            fprintf(report,"native heat 4x MSAA unavailable\n");
            continue;
        }
        const auto failure=capture(api,window,samples,report);
        if(failure)return failure;
    }
    return 0;
}
