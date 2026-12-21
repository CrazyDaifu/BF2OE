// Isolated x86 DLL only. No BF2 install, scene injection, or visible window.
#include "../lens-mvp/source/component.cpp"
#include <fstream>
#include <thread>
#define CHECK(x) do{if(!(x))return __LINE__;}while(false)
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
    dev->Release();DestroyWindow(window);
    return 0;
}
static int synthetic(){
    bf2oe_scene::Reset r;
    r.begin();r.finish(E_FAIL);CHECK(!r.waiting&&!r.generation);
    r.begin();r.finish(S_FALSE);CHECK(!r.waiting&&!r.generation);
    r.begin();r.begin();r.finish(S_OK);r.finish(S_OK);CHECK(!r.waiting);
    r.begin();r.finish(S_OK);CHECK(r.waiting&&r.attempt==5);
    return 0;
}
extern "C" void __stdcall Run(HWND,HINSTANCE,char*,int){
    std::ofstream result("scene-test.txt");
    result<<"policy="<<synthetic()<<std::endl;
    result<<"Reset="<<exercise(false)<<std::endl;
    result<<"ResetEx="<<exercise(true)<<std::endl;
}
