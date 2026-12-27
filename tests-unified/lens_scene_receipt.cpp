// Isolated x86 DLL only. No BF2 install, scene injection, or visible window.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0601
#include "../lens-mvp/source/texture_marker_priority.hpp"
#include <windows.h>
static unsigned keyReads[256],foregroundReads;
static bool heldKeys[256];
static SHORT WINAPI fixture_key(int key){
    if(key<0||key>=256)return 0;
    ++keyReads[key];
    return heldKeys[key]?static_cast<SHORT>(0x8000):0;
}
static HWND WINAPI fixture_foreground(){++foregroundReads;return nullptr;}
static DWORD WINAPI fixture_foreground_owner(HWND,DWORD* pid){if(pid)*pid=GetCurrentProcessId();return 1;}
#define GetAsyncKeyState fixture_key
#define GetForegroundWindow fixture_foreground
#define GetWindowThreadProcessId fixture_foreground_owner
#include "../lens-mvp/source/component.cpp"
#undef GetAsyncKeyState
#undef GetForegroundWindow
#undef GetWindowThreadProcessId
#include "../lens-mvp/source/gpu_surface_budget.hpp"
#include <fstream>
#include <thread>
#define CHECK(x) do{if(!(x))return __LINE__;}while(false)
static int presentation(Device& dev,const D3DPRESENT_PARAMETERS& params){
    coverage::Ref<IDirect3DSwapChain9> primary,secondary;
    CHECK(dev.GetSwapChain(0,primary.out())==S_OK&&primary.p);
    auto extra=params;
    extra.EnableAutoDepthStencil=FALSE;
    extra.BackBufferWidth=80;
    extra.BackBufferHeight=60;
    CHECK(dev.CreateAdditionalSwapChain(&extra,secondary.out())==S_OK&&
          secondary.p&&secondary.p!=primary.p);

    const auto first=dev.frameSerial;
    dev.worldBoundarySeen=true;
    dev.frameComposited=true;
    dev.worldHeat.discard_frame();
    CHECK(SUCCEEDED(secondary.p->Present(nullptr,nullptr,nullptr,nullptr,0)));
    CHECK(dev.frameSerial==first&&dev.worldBoundarySeen&&dev.frameComposited&&
          !dev.worldHeat.pending());

    CHECK(SUCCEEDED(primary.p->Present(nullptr,nullptr,nullptr,nullptr,0)));
    CHECK(dev.frameSerial==first+1&&!dev.worldBoundarySeen&&!dev.frameComposited&&
          dev.worldHeat.pending());
    const HRESULT direct=dev.ext?dev.PresentEx(nullptr,nullptr,nullptr,nullptr,0):
                                 dev.Present(nullptr,nullptr,nullptr,nullptr);
    CHECK(SUCCEEDED(direct)&&dev.frameSerial==first+2);

    // Presenting while a scene is still active forwards the native failure,
    // then the next primary attempt must still own its own retirement.
    CHECK(dev.real->BeginScene()==S_OK);
    const HRESULT failed=dev.Present(nullptr,nullptr,nullptr,nullptr);
    CHECK(dev.real->EndScene()==S_OK);
    CHECK(FAILED(failed)&&dev.frameSerial==first+3);
    CHECK(SUCCEEDED(primary.p->Present(nullptr,nullptr,nullptr,nullptr,0))&&
          dev.frameSerial==first+4);

    // A device wrapper can forward into its primary swap wrapper. The nested
    // successful call may reach D3D, but cannot retire the outer frame again.
    {
        PresentScope outer(dev);
        outer.before();
        CHECK(dev.frameSerial==first+5);
        const HRESULT hr=primary.p->Present(nullptr,nullptr,nullptr,nullptr,0);
        CHECK(SUCCEEDED(hr)&&outer.after(hr)==hr&&dev.frameSerial==first+5);
    }
    CHECK(SUCCEEDED(primary.p->Present(nullptr,nullptr,nullptr,nullptr,0))&&
          dev.frameSerial==first+6);
    return 0;
}
static int hotkeys(Device& ordinary){
    CHECK(!configuredDebugHotkeys&&!ordinary.performance.enabled());
    const auto ordinaryMode=ordinary.mode;
    for(int key:{VK_F6,VK_F7,VK_F8,VK_F9,VK_F10,VK_CONTROL})heldKeys[key]=true;
    std::fill_n(keyReads,256,0u);
    foregroundReads=0;
    {
        PresentScope scope(ordinary);
        scope.before();
        CHECK(scope.after(S_OK)==S_OK&&scope.began==0);
    }
    CHECK(!foregroundReads&&std::all_of(std::begin(keyReads),std::end(keyReads),[](unsigned n){return !n;}));
    CHECK(ordinary.mode==ordinaryMode&&!ordinary.motionSchedule.active()&&
          !ordinary.manualCapture.active()&&!ordinary.performance.recording());
    auto& frame=ordinary.performance.frame();
    {
        bf2oe_perf::Timer timer(frame,bf2oe_perf::Composite);
        bf2oe_perf::DiagnosticTimer diagnostic(frame.diagnostic,4);
    }
    CHECK(!frame.cost[bf2oe_perf::Composite].calls&&!frame.diagnostic.cost[4].calls);

    std::fill_n(heldKeys,256,false);
    struct RestoreConfiguration {
        DWORD effects=configuredEffects;
        ~RestoreConfiguration(){configuredEffects=effects;configuredDebugHotkeys=false;}
    } restore;
    configuredDebugHotkeys=true;
    ordinary.real->AddRef();
    Device optedIn(ordinary.real,ordinary.owner);
    CHECK(optedIn.performance.enabled());
    heldKeys[VK_F8]=true;
    optedIn.tick();
    CHECK(optedIn.mode==LensMode::Force&&keyReads[VK_F8]==1&&keyReads[VK_F9]==1&&
          keyReads[VK_F6]==1&&keyReads[VK_F7]==1&&foregroundReads==1);
    heldKeys[VK_F8]=false;
    heldKeys[VK_F9]=true;
    optedIn.tick();
    CHECK(optedIn.mode==LensMode::Normal);

    std::fill_n(keyReads,256,0u);
    std::fill_n(heldKeys,256,false);
    heldKeys[VK_F10]=heldKeys[VK_CONTROL]=true;
    configuredEffects=0;
    ordinary.real->AddRef();
    Device diagnosticOnly(ordinary.real,ordinary.owner);
    CHECK(diagnosticOnly.mode==LensMode::Off&&diagnosticOnly.performance.enabled());
    {
        PresentScope scope(diagnosticOnly);
        scope.before();
        CHECK(scope.after(S_OK)==S_OK&&scope.began!=0);
    }
    CHECK(keyReads[VK_F10]==1&&keyReads[VK_CONTROL]==1&&keyReads[VK_F6]==1&&keyReads[VK_F7]==1&&
          !keyReads[VK_F8]&&!keyReads[VK_F9]&&diagnosticOnly.mode==LensMode::Off);
    std::fill_n(heldKeys,256,false);
    return 0;
}
static int v1_optical_boundary(Device& dev){
    coverage::Ref<IDirect3DSurface9> primary,offscreen,other;
    D3DSURFACE_DESC desc{};
    CHECK(dev.real->GetRenderTarget(0,primary.out())==S_OK&&primary.p&&primary.p->GetDesc(&desc)==S_OK);
    CHECK(dev.real->CreateRenderTarget(desc.Width,desc.Height,desc.Format,desc.MultiSampleType,
          desc.MultiSampleQuality,FALSE,offscreen.out(),nullptr)==S_OK);
    CHECK(dev.real->CreateRenderTarget(desc.Width,desc.Height,desc.Format,desc.MultiSampleType,
          desc.MultiSampleQuality,FALSE,other.out(),nullptr)==S_OK);
    CHECK(dev.real->SetRenderTarget(0,offscreen.p)==S_OK);
    struct RestoreRegistration {
        bool previous=shaderReduxWorldRegistered.exchange(true);
        ~RestoreRegistration(){shaderReduxWorldRegistered.store(previous);}
    } restoreRegistration;
    dev.gameSceneBegun=true;
    primarySceneDevice=&dev;
    D3DVIEWPORT9 full{};
    CHECK(dev.real->GetViewport(&full)==S_OK);

    // V1-only optical demand. No world-heat staging is required for an optic
    // to observe a proved offscreen world boundary, including the ownership
    // handshake. Merely matching the same dimensions is insufficient.
    for(unsigned seq=1;seq<=4;++seq){
        ++dev.frameSerial;
        auto& receipt=dev.performance.frame().sceneReceipt;
        receipt={};
        dev.modelPass.retire();
        CHECK(dev.real->SetViewport(&full)==S_OK);
        const auto entered=dev.shaderredux_clear_domain(dev.real);
        CHECK(entered.color==uintptr_t(offscreen.p)&&entered.depth&&
              dev.shaderReduxClear.begin(dev.frameSerial,entered));
        dev.shaderredux_world_clear(bf2oe_shaderredux_stage::BeforeWorldClear,dev.real,seq,S_OK);
        const HRESULT native=dev.real->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1.f,0);
        CHECK(native==S_OK);
        dev.shaderredux_world_clear(bf2oe_shaderredux_stage::AfterWorldClear,dev.real,seq,S_OK);
        if(seq==3){
            auto different=full;
            --different.Width;
            CHECK(dev.real->SetViewport(&different)==S_OK);
        }
        const HRESULT observed=seq==4?E_FAIL:native;
        const bool verified=dev.finish_shaderredux_world_clear(observed,entered);
        const bool shouldAccept=seq<=2;
        CHECK(verified==shouldAccept&&!dev.shaderReduxMaskDomain.color);
        dev.modelPass.boundary(dev.auxiliary,observed,verified);
        const auto view=bf2oe_scene::Snapshot::read(dev.auxiliary);
        CHECK(receipt.sceneValid==shouldAccept&&
              (!shouldAccept||(receipt.back==view.back&&receipt.scene.matches(view.bound))));
        CHECK(view.bound.full()&&view.bound.color!=view.back&&
              dev.modelPass.owns(view)==shouldAccept);
        if(seq==2){
            CHECK(dev.real->SetRenderTarget(0,other.p)==S_OK);
            CHECK(dev.Clear(0,nullptr,D3DCLEAR_TARGET,0,1.f,0)==S_OK);
            CHECK(dev.real->SetRenderTarget(0,offscreen.p)==S_OK);
            CHECK(dev.modelPass.owns(bf2oe_scene::Snapshot::read(dev.auxiliary))&&receipt.sceneValid);
            CHECK(dev.Clear(0,nullptr,D3DCLEAR_TARGET,0,1.f,0)==S_OK);
            CHECK(!dev.modelPass.owns(bf2oe_scene::Snapshot::read(dev.auxiliary))&&!receipt.sceneValid);
        }
    }
    CHECK(dev.real->SetRenderTarget(0,primary.p)==S_OK);
    dev.gameSceneBegun=false;
    primarySceneDevice=nullptr;
    return 0;
}
static int large_view_budget(IDirect3DDevice9* device){
    using namespace bf2oe_gpu_surface;
    D3DCAPS9 caps{};
    CHECK(device->GetDeviceCaps(&caps)==S_OK);
    for(const auto size:{std::array<UINT,2>{3440,1440},std::array<UINT,2>{3840,2160}}){
        const auto w=size[0],h=size[1];
        CHECK(allows(caps,w,h,4,0,ColorTargetBudget));
        coverage::Ref<IDirect3DSurface9> rt;
        CHECK(device->CreateRenderTarget(w,h,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,
              0,FALSE,rt.out(),nullptr)==S_OK);
        bf2oe_model::Pass aperture;
        masked_zoom::Context zoom;
        CHECK(aperture.prepare(device,rt.p,zoom)==S_OK&&aperture.geometry.width==w&&
              aperture.geometry.height==h&&zoom.gpu.width==w&&zoom.gpu.height==h);
    }
    CHECK(!allows(caps,3840,2160,4,16*MiB,ColorTargetBudget));
    CHECK(!allows(caps,caps.MaxTextureWidth+1,1,4,0,ColorTargetBudget));
    return 0;
}
static int exercise(bool ex){
    using namespace bf2oe_scene;
    auto window=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,320,240,nullptr,nullptr,selfModule,nullptr);
    CHECK(window);
    IDirect3D9Ex* dx=nullptr;
    if(ex)CHECK(Direct3DCreate9Ex(D3D_SDK_VERSION,&dx)==S_OK);
    IDirect3D9* api=ex?dx:Direct3DCreate9(D3D_SDK_VERSION);
    CHECK(api);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE;pp.hDeviceWindow=window;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.BackBufferWidth=320;pp.BackBufferHeight=240;
    pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D16;
    IDirect3DDevice9* raw=nullptr;
    IDirect3DDevice9Ex* extended=nullptr;
    const auto flags=D3DCREATE_SOFTWARE_VERTEXPROCESSING;
    if(ex){
        CHECK(dx->CreateDeviceEx(0,D3DDEVTYPE_HAL,window,flags,&pp,nullptr,&extended)==S_OK);
        raw=extended;
    }else CHECK(api->CreateDevice(0,D3DDEVTYPE_HAL,window,flags,&pp,&raw)==S_OK);
    auto factory=new Factory(api);
    auto dev=new Device(raw,factory);
    factory->Release();
    auto warm=[&](UINT w){
        coverage::Ref<IDirect3DSurface9> rt;
        if(raw->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,rt.out())!=S_OK)return false;
        dev->draw_marker(rt.p);
        return dev->modelPass.geometry.width==w&&dev->zoom.gpu.raw.seedPixel.p&&
               dev->zoom.gpu.width==w&&!dev->modelPass.preparePending;
    };
    dev->mode=LensMode::Force;
    CHECK(warm(320));
    auto& r=dev->resetTrace;
    auto reset=[&](){return ex?dev->ResetEx(&pp,nullptr):dev->Reset(&pp);};
    pp.EnableAutoDepthStencil=FALSE;
    CHECK(reset()==S_OK&&r.attempt==1&&r.generation==1);
    CHECK(dev->modelPass.preparePending&&!dev->modelPass.geometry.width&&!dev->zoom.gpu.raw.seedPixel.p);
    auto frame=[&](){
        Frame f;f.stamp(r,9120,uintptr_t(raw),uintptr_t(dev->auxiliary),uintptr_t(dev));
        f.boundary(S_OK,Snapshot::read(raw));return f;
    };
    CHECK(!frame().recovery(r));
    pp.EnableAutoDepthStencil=TRUE;pp.BackBufferWidth=400;
    CHECK(reset()==S_OK&&r.generation==2);
    CHECK(dev->mode==LensMode::Force&&warm(400));
    auto f=frame();
    CHECK(f.recovery(r)&&f.scene.vp.Width==400&&f.wrapperDevice==uintptr_t(dev));
    auto cached=Snapshot::read(raw,&f.scene);
    CHECK(cached.bound.matches(f.scene)&&cached.back==f.back);
    auto early=f;early.clearTid=0;CHECK(!early.recovery(r));
    bool foreign=true;
    std::thread t([&](){foreign=f.recovery(r);});t.join();
    CHECK(!foreign);
    auto other=f;other.back++;CHECK(!other.recovery(r));
    other=f;other.boundary(E_FAIL,{});CHECK(!other.recovery(r));
    other=f;other.scene.vp.X++;CHECK(!other.scene.matches(f.scene));
    other=f;other.scene.depth++;CHECK(!other.scene.matches(f.scene));
    Reset replacement;CHECK(!f.recovery(replacement));
    CHECK(reset()==S_OK&&!f.recovery(r)&&frame().recovery(r));
    if(!ex){
        IDirect3DSurface9* held=nullptr;
        CHECK(raw->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&held)==S_OK);
        const auto failure=reset();
        held->Release();
        CHECK(FAILED(failure)&&r.generation==3&&r.attempt==4&&!r.waiting);
        CHECK(reset()==S_OK&&r.generation==4&&r.attempt==5&&frame().recovery(r));
        f.candidate();
        f.firstGate="fixture";f.preFire=1;f.postFire=2;f.snapshot="opaque_fallback";
        f.modelTiming.note(77,55,1,0);
        f.modelTiming.poseQpc=100;f.modelTiming.matchQpc=111;f.modelTiming.submitQpc=114;
        auto mixed=f.modelTiming;mixed.note(77,55,1,1);CHECK(mixed.conflict);
        bf2oe_perf::Job j;j.frames.resize(3);j.frames[0].sceneReceipt=f;
        j.frequency=1000;j.before=1;j.after=2;
        for(unsigned n=0;n<3;++n)j.frames[n].serial=n+8;
        CHECK(!j.pending_sample(8)&&!j.pending_sample(11));
        CHECK(j.pending_sample(9)==&j.frames[1].sceneReceipt.lens);
        j.thermalGap=true;CHECK(!j.pending_sample(10));j.thermalGap=false;
        j.frames[1].diagnostic.hadAds=j.frames[2].diagnostic.hadAds=true;
        j.frames[2].intervalTicks=17;
        auto& sample=j.frames[2].sceneReceipt.lens;
        sample.summary="valid";sample.valid=true;sample.pixels=321;sample.channel=5;
        sample.eligibleChannels=5;sample.slots[0]=0;sample.slots[2]=13;
        sample.box[0]=10;sample.box[1]=20;sample.box[2]=40;sample.box[3]=51;
        auto& confirmed=j.frames[0].diagnostic.thermal;
        confirmed.maskReady=true;
        confirmed.note_submission(true,false,false);
        j.frames[1].diagnostic.thermal.note_submission(true,false,true);
        j.frames[2].diagnostic.thermal.note_submission(false,true,false);
        bf2oe_manual_capture::Job k;k.sceneReceipt=f;k.lights.resize(2);
        k.lights[1].boundaryCount=1;k.lights[1].boundaryHr=E_FAIL;
        std::ofstream("f6.json")<<bf2oe_perf::json(j);
        std::ofstream("f7.json")<<bf2oe_manual_capture::summary(k,{});
    }
    int result=presentation(*dev,pp);
    if(!result&&!ex)result=hotkeys(*dev);
    if(!result&&!ex)result=v1_optical_boundary(*dev);
    if(!result&&!ex)result=large_view_budget(raw);
    dev->Release();DestroyWindow(window);
    return result;
}
static int synthetic(){
    bf2oe_scene::Reset r;
    r.begin();r.finish(E_FAIL);CHECK(!r.waiting&&!r.generation);
    r.begin();r.finish(S_FALSE);CHECK(!r.waiting&&!r.generation);
    r.begin();r.begin();r.finish(S_OK);r.finish(S_OK);CHECK(!r.waiting);
    r.begin();r.finish(S_OK);CHECK(r.waiting&&r.attempt==5);
    return 0;
}
static int stock_heat_shader_policy(){
    constexpr DWORD move=(2u<<D3DSI_INSTLENGTH_SHIFT)|D3DSIO_MOV;
    DWORD code[]{0,move,0x800f0001u,0xa0e40000u,
        move,0x802f0800u,0x80e40001u,D3DSIO_END};
    for(DWORD version:{D3DPS_VERSION(2,0),D3DPS_VERSION(2,1)}){
        code[0]=version;
        CHECK(bf2oe_shader_depth::uses_clip_depth(code,std::size(code)));
        const auto rgb=bf2oe_ps_id::rewrite(code,std::size(code),96,true);
        CHECK(rgb.eligible&&rgb.slots==3&&rgb.code.size()==std::size(code)+3);
        CHECK(std::equal(code,code+4,rgb.code.begin())&&rgb.code[4]==move&&
              rgb.code[5]==0x80070001u&&rgb.code[6]==(0xa0e40000u|rgb.constant)&&
              std::equal(code+4,code+8,rgb.code.begin()+7));
        CHECK(!bf2oe_ps_id::rewrite(code,std::size(code),2,true).eligible);
        code[6]=0x80000001u;
        CHECK(!bf2oe_ps_id::rewrite(code,std::size(code),96,true).eligible);
        code[6]=0x80e40001u;
    }
    code[0]=D3DPS_VERSION(2,2);
    CHECK(!bf2oe_shader_depth::uses_clip_depth(code,std::size(code)));
    return 0;
}
extern "C" void __stdcall Run(HWND,HINSTANCE,char*,int){
    std::ofstream result("scene-test.txt");
    result<<"policy="<<synthetic()<<std::endl;
    result<<"stockHeatShader="<<stock_heat_shader_policy()<<std::endl;
    result<<"Reset="<<exercise(false)<<std::endl;
    result<<"ResetEx="<<exercise(true)<<std::endl;
}
