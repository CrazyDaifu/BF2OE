// Standalone D3D9 HAL fixture. Use the same freshly compiled shaders as
// the lens component and link d3d9.lib, user32.lib. Readback is test-only.
#include "gpu_summary.hpp"
#include "capture_projection_policy.hpp"
#include "gpu_initial_proof.hpp"
#include "masked_zoom.hpp"

using coverage::Ref;
#define CHECK(x) do{ if(!(x))return __LINE__; }while(false)
// Exhaust all 4x4 interiors with a background border. Promotions must
// reproduce the reference selector pixel for pixel, including corner contacts.
static int compare_runs(){
    unsigned accepted[2]{};
    for(unsigned bits=0;bits<65536;++bits){
        DWORD pixels[36]{};
        std::vector<gpu_summary::Row> rows(6);
        for(unsigned y=1;y<=4;++y){
            auto& r=rows[y];
            for(unsigned x=1;x<=4;++x)if(bits&(1u<<(4*(y-1)+x-1))){
                pixels[6*y+x]=0xff010000u;
                if(!r.count)r.left=float(x);
                else if(x>r.right+1)r.bad=-2-r.right;
                r.right=float(x);++r.count;
            }
        }
        auto proof=gpu_summary::prove_whole_runs(rows,6,6);
        const bool whole=proof.eligible_region();
        if(!whole)proof=gpu_summary::prove_split(rows,6,6);
        if(!proof.eligible_region())continue;
        ++accepted[whole];
        auto cpu=bf2oe_region::select_region({reinterpret_cast<const uint8_t*>(pixels),sizeof pixels,6,6,24},{3,3});
        CHECK(cpu.eligible_region()&&cpu.area==proof.area);
        CHECK(cpu.centroid_x==proof.centroid_x&&cpu.centroid_y==proof.centroid_y);
        for(unsigned y=0;y<6;++y)for(unsigned x=0;x<6;++x){
            const auto& r=rows[y];
            const bool selected=whole?pixels[6*y+x]!=0:r.count&&x>=r.left&&x<=r.right;
            CHECK(selected==bool(cpu.mask[6*y+x]));
        }
    }
    CHECK(accepted[0]&&accepted[1]);
    return 0;
}
// A 575-pixel glass projection extends over a smaller visible opening.
// The optical transition must leave opaque rim pixels alone without
// shrinking the captured glass, erasing foreground or changing the gain.
static int check_raw_edge(IDirect3DDevice9* d){
    constexpr unsigned w=1600,h=900;
    constexpr int cx=806,cy=436;
    const D3DVIEWPORT9 viewport{0,0,w,h,0,1};
    D3DVIEWPORT9 saved{};
    Ref<IDirect3DSurface9> original,target,read,surface;
    Ref<IDirect3DTexture9> mask,bounds;
    CHECK(SUCCEEDED(d->GetRenderTarget(0,original.out()))&&SUCCEEDED(d->GetViewport(&saved)));
    CHECK(SUCCEEDED(d->CreateRenderTarget(w,h,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,target.out(),nullptr)));
    CHECK(SUCCEEDED(d->CreateOffscreenPlainSurface(w,h,D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,read.out(),nullptr)));
    CHECK(SUCCEEDED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,mask.out(),nullptr)));
    CHECK(SUCCEEDED(mask.p->GetSurfaceLevel(0,surface.out())));
    CHECK(SUCCEEDED(d->CreateTexture(1,1,1,0,D3DFMT_A32B32G32R32F,D3DPOOL_MANAGED,bounds.out(),nullptr)));
    D3DLOCKED_RECT data{};
    CHECK(SUCCEEDED(bounds.p->LockRect(0,&data,nullptr,0)));
    float box[4]={cx-287,cy-287,cx+288,cy+288};
    std::memcpy(data.pBits,box,sizeof box);
    CHECK(SUCCEEDED(bounds.p->UnlockRect(0)));
    auto disc=[&](int radius,DWORD color,int dx=0){
        std::vector<D3DRECT> scan;
        for(int y=-radius;y<=radius;++y){
            int x=int(std::sqrt(double(radius*radius-y*y)));
            scan.push_back({cx+dx-x,cy+y,cx+dx+x+1,cy+y+1});
        }
        return d->Clear(UINT(scan.size()),scan.data(),D3DCLEAR_TARGET,color,1,0);
    };
    CHECK(SUCCEEDED(d->SetRenderTarget(0,surface.p)));
    CHECK(SUCCEEDED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0)));
    CHECK(SUCCEEDED(disc(287,0xff010000)));
    CHECK(SUCCEEDED(d->SetRenderTarget(0,target.p)));
    masked_zoom::Context compositor;
    // Visible depth can include a decorative inner rim. Exercise the
    // single-column row texture used from the first proof through follow.
    gpu_seed_runs::Context liveRuns;
    gpu_seed_runs::Result aperture;
    float control[4]{};
    for(unsigned pct:{1u,10u,25u,50u,100u}){
        bf2oe_gpu_zoom::transition_control(control,pct,0);
        CHECK(control[1]==.125f&&control[2]==.20f);
    }
    bf2oe_gpu_zoom::transition_control(control,25,-5);
    CHECK(std::abs(control[1]*.95f+.05f-.125f)<.00001f);
    bf2oe_gpu_zoom::transition_control(control,25,-20);
    CHECK(control[1]==0);
    bf2oe_gpu_zoom::transition_control(control,0,0);
    CHECK(control[0]==0&&control[1]==0);
    // Uniform gray isolates vignetting. Check center, guard and gain.
    int lastStart=288;
    for(float ratio:{1.f,1.1f,1.5f,2.f,4.f}){
        CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xffc8c8c8,1,0)==S_OK);
        masked_zoom::Settings cfg{};
        cfg.centerX=cx;cfg.centerY=cy;cfg.ratio=ratio;cfg.spatialPercent=25;
        cfg.liveBounds=bounds.p;
        CHECK(d->BeginScene()==S_OK);
        auto result=masked_zoom::render_gpu_data(d,compositor,mask.p,w,h,
            {cx-287,cy-287,cx+288,cy+288},{target.p,nullptr,viewport,true},cfg,0,masked_zoom::FailPoint::none,nullptr);
        CHECK(result.drawn&&result.restored&&d->EndScene()==S_OK);
        CHECK(d->GetRenderTargetData(target.p,read.p)==S_OK&&read.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
        auto* line=(DWORD*)((BYTE*)data.pBits+cy*data.Pitch);
        int start=288,lowest=200;
        for(int x=0;x<=287;++x){
            int value=line[cx+x]&255;
            if(value<200)start=(std::min)(x,start);
            lowest=(std::min)(lowest,value);
            CHECK(value<=200);
            if(ratio==1||x<=140||x>=230)CHECK(value==200);
        }
        CHECK(read.p->UnlockRect()==S_OK);
        CHECK(std::abs(lowest-(200-24*(1-1/ratio)))<=1);
        if(ratio>1)CHECK(start<lastStart);
        lastStart=start;
    }
    std::vector<uint8_t> binary(w*h);
    for(int y=-287;y<=287;++y)for(int x=-287;x<=287;++x)
        binary[(cy+y)*w+cx+x]=x*x+y*y<=287*287;
    // Static GPU, live GPU, seed rows, managed CPU upload and pre-scaled proof.
    for(int kind:{0,1,2,3,4,5,6})for(int scale:{0,-5})for(bool guard:{false,true}){
        // Wide rim, centered and displaced: model a visible opening
        // smaller than the glass projection, without reading live bounds.
        const bool seed=kind==2||kind>=5;
        const int outer=kind==2?253:287,inner=seed?237:253;
        const int dx=kind==6?5:0;
        if(!guard&&((seed&&scale==0)||kind==4)){
            CHECK(SUCCEEDED(d->SetRenderTarget(0,surface.p)));
            CHECK(SUCCEEDED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0)));
            CHECK(SUCCEEDED(disc(kind==4&&scale<0?273:outer,0xff010000)));
            CHECK(SUCCEEDED(d->SetRenderTarget(0,target.p)));
            CHECK(SUCCEEDED(d->BeginScene()));
            if(seed)aperture=gpu_seed_runs::evaluate(d,liveRuns,mask.p,w,h,w/2,h/2);
            CHECK(SUCCEEDED(d->EndScene())&&(!seed||(aperture.eligible&&aperture.restored)));
        }
        CHECK(SUCCEEDED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff101010,1,0)));
        CHECK(SUCCEEDED(disc(inner,0xffeeeeee,dx)));
        D3DRECT mark{cx+57,cy-8,cx+64,cy+8};
        CHECK(SUCCEEDED(d->Clear(1,&mark,D3DCLEAR_TARGET,0xff202020,1,0)));
        masked_zoom::Settings cfg{};
        cfg.centerX=cx;cfg.centerY=cy;cfg.spatialPercent=guard?25u:0u;cfg.ratio=1.5f;
        if(kind==1||seed)cfg.liveBounds=seed?aperture.bounds:bounds.p;
        cfg.seedRows=seed;
        const float radius=287.5f*(1.f+.01f*scale)+5.f;
        cfg.transitionBounds[0]=cx+.5f-radius;cfg.transitionBounds[1]=cy+.5f-radius;
        cfg.transitionBounds[2]=cx+.5f+radius;cfg.transitionBounds[3]=cy+.5f+radius;
        CHECK(SUCCEEDED(d->BeginScene()));
        cfg.fallbackScale=scale;
        cfg.fallbackBounds={UINT(cx-outer),UINT(cy-outer),UINT(cx+outer+1),UINT(cy+outer+1)};
        const masked_zoom::Domain domain{target.p,nullptr,viewport,true};
        masked_zoom::Replay replay;
        auto r=kind==3?masked_zoom::render(d,compositor,{w,h,binary.data(),binary.size()},domain,cfg,
                masked_zoom::FailPoint::none,&replay):
            masked_zoom::render_gpu_data(d,compositor,seed?aperture.rows:mask.p,w,h,
                cfg.fallbackBounds,domain,cfg,scale,masked_zoom::FailPoint::none,&replay,1,kind==4);
        CHECK(r.drawn&&r.restored);
        const char* paths[]={"texture","live","rows","cpu_upload","pre_scaled","rows","rows"};
        CHECK(r.maskPath&&!std::strcmp(r.maskPath,paths[kind]));
        CHECK((r.edgeReserve>0)==guard);
        CHECK((r.largeReserve>r.edgeReserve)==guard);
        const float firstReserve=r.edgeReserve;
        // Details-off replays the same captured image and region.
        if(guard&&scale<0){
            CHECK(SUCCEEDED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff101010,1,0)));
            r=masked_zoom::redraw(d,compositor,replay);
            CHECK(r.edgeReserve==firstReserve);
        }
        CHECK(SUCCEEDED(d->EndScene())&&r.drawn&&r.restored);
        CHECK(SUCCEEDED(d->GetRenderTargetData(target.p,read.p)));
        CHECK(SUCCEEDED(read.p->LockRect(&data,nullptr,D3DLOCK_READONLY)));
        auto value=[&](int x,int y){return reinterpret_cast<DWORD*>(static_cast<char*>(data.pBits)+(cy+y)*data.Pitch)[cx+x]&255;};
        unsigned leaks=0;
        for(int y=-287;y<=287;++y)for(int x=-287;x<=287;++x)
            if((x-dx)*(x-dx)+y*y>=(inner+2)*(inner+2)&&value(x,y)>32)++leaks;
        bool center=value(90,0)<64&&value(60,0)>200;
        CHECK(SUCCEEDED(read.p->UnlockRect()));
        CHECK(center);
        // A 5% inset already covers most of the narrow test rim.
        if(guard)CHECK(leaks==0);
        else if(kind!=2||scale==0)CHECK(leaks>0);
    }
    // Screenshot-sized aperture. Encode scene position in G, brightness
    // in B, so shading and UV displacement can be checked independently.
    CHECK(d->SetRenderTarget(0,surface.p)==S_OK);
    CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0)==S_OK&&disc(175,0xff010000)==S_OK);
    CHECK(d->SetRenderTarget(0,target.p)==S_OK);
    CHECK(bounds.p->LockRect(0,&data,nullptr,0)==S_OK);
    const float testBounds[]={cx-175,cy-175,cx+176,cy+176};
    std::memcpy(data.pBits,testBounds,sizeof testBounds);
    CHECK(bounds.p->UnlockRect(0)==S_OK);
    CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff0000c8,1,0)==S_OK);
    for(int x=0;x<=180;++x){
        D3DRECT stripe{cx+x,cy-2,cx+x+1,cy+3};
        CHECK(d->Clear(1,&stripe,D3DCLEAR_TARGET,0xff0000c8u|(unsigned(x)<<8),1,0)==S_OK);
    }
    masked_zoom::Settings cfg{};
    cfg.centerX=cx;cfg.centerY=cy;cfg.ratio=1.5f;cfg.spatialPercent=25;
    cfg.liveBounds=bounds.p;
    CHECK(d->BeginScene()==S_OK);
    auto sampled=masked_zoom::render_gpu_data(d,compositor,mask.p,w,h,
        {cx-175,cy-175,cx+176,cy+176},{target.p,nullptr,viewport,true},cfg,0,masked_zoom::FailPoint::none,nullptr);
    CHECK(sampled.drawn&&sampled.restored&&d->EndScene()==S_OK);
    CHECK(d->GetRenderTargetData(target.p,read.p)==S_OK&&read.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
    auto* row=(DWORD*)((BYTE*)data.pBits+cy*data.Pitch)+cx;
    float coordinate[181]{},peak=0;
    for(int x=0;x<=180;++x){
        const auto blue=row[x]&255,green=(row[x]>>8)&255;
        CHECK(blue>=191&&blue<=200);
        coordinate[x]=green*200.f/blue;
        if(x<=100)CHECK(blue==200&&std::fabs(coordinate[x]-x/1.5f)<1.f);
        if(x>=150)CHECK(blue==200&&green==unsigned(x));
        if(x>=8)peak=(std::max)(peak,(coordinate[x]-coordinate[x-8])/8);
    }
    CHECK(read.p->UnlockRect()==S_OK&&peak>2.f&&peak<2.75f);
    CHECK(SUCCEEDED(d->SetRenderTarget(0,original.p))&&SUCCEEDED(d->SetViewport(&saved)));
    return 0;
}
#ifdef BF2OE_EDGE_SUITE
extern "C" int test_optical_edge(IDirect3D9* api,HWND window){
    D3DPRESENT_PARAMETERS p{};
    p.Windowed=TRUE;p.SwapEffect=D3DSWAPEFFECT_DISCARD;p.hDeviceWindow=window;
    p.BackBufferWidth=320;p.BackBufferHeight=180;p.BackBufferFormat=D3DFMT_X8R8G8B8;
    Ref<IDirect3DDevice9> dev;
    CHECK(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,dev.out())==S_OK);
    return check_raw_edge(dev.p);
}
#else
int main(){
    {
        using bf2oe_capture_projection::first_person_rows;
        const float w[]{0,0,1,0},stock[]{0,0,1.000667095f,-.01f};
        CHECK(first_person_rows(stock,w));
        // CND F7, 0.04 near plane, rotated camera with translation.
        const DWORD words[]{1060365757,1025055014,3208042576,3272953165,
                            1060334318,1025028259,3208010622,3272924452};
        float p[8];std::memcpy(p,words,sizeof p);
        CHECK(first_person_rows(p,p+4));
        p[3]+=.03f;CHECK(!first_person_rows(p,p+4));
        p[3]-=.03f;p[1]+=.001f;CHECK(!first_person_rows(p,p+4));
        const float world[]{0,0,1.00004f,-.04f},mixed[]{0,0,1.0026738f,-.01f};
        CHECK(!first_person_rows(world,w)&&!first_person_rows(mixed,w));
        CHECK(!first_person_rows(w,stock));
        // Two AATW_LAC Ejod Desert 6 samples, then world draws from each.
        const DWORD ejod[][8]={
            {3212607877,1036048445,1040863306,1116089883,3212607877,1036048445,1040863306,1116091194},
            {3212561180,3127165887,1043914378,1121310693,3212561180,3127165887,1043914378,1121312004},
            {3212609532,1036049709,1040864213,1116081587,3212607877,1036048445,1040863306,1116091194},
            {3212562830,3127167386,1043915590,1121302919,3212561180,3127165887,1043914378,1121312004}
        };
        for(unsigned i=0;i<4;++i){
            std::memcpy(p,ejod[i],sizeof p);
            CHECK(first_person_rows(p,p+4)==(i<2));
        }
        // Burning Sands after Ejod, same session. Both draws have 36
        // vertices, 32 triangles and AlphaEnvMap. Only the first is 1P.
        const DWORD returned[][8]={
            {1057117220,1025343049,3210485540,3307142659,1057117220,1025343049,3210485540,3307142618},
            {1057117675,1025343599,3210486309,3307143501,1057117220,1025343049,3210485540,3307142618}
        };
        for(unsigned i=0;i<2;++i){
            std::memcpy(p,returned[i],sizeof p);
            CHECK(first_person_rows(p,p+4)==(i==0));
        }
        const float farWorld[]{0,0,1,-.08f},almost[]{0,0,1.00000012f,-.01f};
        CHECK(!first_person_rows(farWorld,w)&&!first_person_rows(almost,w));
        // New near/far combinations need independent, current view evidence.
        static float vp[16]{},depth=0,nearZ=0;
        const auto live=+[](const float* a,const float* b) noexcept {
            return bf2oe_capture_projection::matches_near_view(a,b,vp,depth,nearZ);
        };
        for(float n:{.015f,.025f,.05f})for(float farZ:{12.f,48.f,800.f,10000001.f}){
            nearZ=n;depth=farZ/(farZ-n);
            const float viewW[]{.6f,0.f,.8f,123.5f};
            float viewZ[4]{};
            for(unsigned i=0;i<4;++i){
                vp[4*i+3]=viewW[i];
                vp[4*i+2]=viewZ[i]=depth*(viewW[i]-(i==3?n:0.f));
            }
            CHECK(!first_person_rows(viewZ,viewW));
            CHECK(first_person_rows(viewZ,viewW,live));
            CHECK(!first_person_rows(farWorld,w,live));
            vp[14]+=.01f;CHECK(!first_person_rows(viewZ,viewW,live));
            vp[14]=viewZ[3];nearZ+=.01f;
            CHECK(!first_person_rows(viewZ,viewW,live));
            nearZ=n;vp[3]=0.f;CHECK(!first_person_rows(viewZ,viewW,live));
        }
        CHECK(!first_person_rows(w,w));
    }
    if(int failure=compare_runs())return failure;
    constexpr UINT w=320,h=180;
    struct Window {
        HWND hwnd=CreateWindowW(L"STATIC",L"Lens test",WS_POPUP,0,0,w,h,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        ~Window(){if(hwnd)DestroyWindow(hwnd);}
    } window;
    Ref<IDirect3D9> api;api.p=Direct3DCreate9(D3D_SDK_VERSION);
    CHECK(api.p&&window.hwnd);
    D3DPRESENT_PARAMETERS p{};
    p.Windowed=TRUE;p.SwapEffect=D3DSWAPEFFECT_DISCARD;p.hDeviceWindow=window.hwnd;
    p.BackBufferWidth=w;p.BackBufferHeight=h;p.BackBufferFormat=D3DFMT_X8R8G8B8;
    Ref<IDirect3DDevice9> dev;
    CHECK(SUCCEEDED(api.p->CreateDevice(0,D3DDEVTYPE_HAL,window.hwnd,
        D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,dev.out())));
    auto* d=dev.p;
    if(int failure=check_raw_edge(d))return failure;
    Ref<IDirect3DTexture9> visible,raw;
    for(auto* t:{&visible,&raw})
        CHECK(SUCCEEDED(d->CreateTexture(w,h,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,t->out(),nullptr)));
    auto fill=[=](IDirect3DTexture9* t,int dx,int margin,bool hole){
        D3DLOCKED_RECT data{};
        if(FAILED(t->LockRect(0,&data,nullptr,0)))return false;
        for(int y=0;y<int(h);++y){
            auto* row=reinterpret_cast<DWORD*>(static_cast<char*>(data.pBits)+y*data.Pitch);
            for(int x=0;x<int(w);++x){
                const bool inside=x>=120+dx-margin&&x<200+dx+margin&&y>=60-margin&&y<120+margin;
                row[x]=inside&&!(hole&&x==145&&y==96)?0xff010000u:0u;
            }
        }
        return SUCCEEDED(t->UnlockRect(0));
    };
    gpu_summary::Context ctx;
    CHECK(SUCCEEDED(d->BeginScene()));
    CHECK(gpu_summary::warm_glass(d,ctx));
    CHECK(SUCCEEDED(d->EndScene()));
    const D3DVIEWPORT9 vp{0,0,w,h,0,1};
    Ref<IDirect3DSurface9> copy;
    CHECK(SUCCEEDED(d->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,copy.out(),nullptr)));
    auto test=[&](int dx,bool hole,unsigned level,bool allowPrior,bool expect){
        CHECK(fill(visible.p,dx,0,hole));
        CHECK(SUCCEEDED(d->BeginScene()));
        const gpu_summary::GlassKey key{1,2,3,4,5};
        auto r=gpu_summary::evaluate(d,ctx,visible.p,vp,false,80,nullptr,nullptr,nullptr,&key,level,allowPrior);
        CHECK(SUCCEEDED(d->EndScene()));
        CHECK(r.restored&&r.glassBounds&&!r.rowReadback);
        Ref<IDirect3DSurface9> src;D3DLOCKED_RECT data{};
        CHECK(SUCCEEDED(r.glassBounds->GetSurfaceLevel(0,src.out())));
        CHECK(SUCCEEDED(d->GetRenderTargetData(src.p,copy.p)));
        CHECK(SUCCEEDED(copy.p->LockRect(&data,nullptr,D3DLOCK_READONLY)));
        auto* b=static_cast<float*>(data.pBits);
        const bool ok=expect?(b[0]==120+dx&&b[1]==60&&b[2]==200+dx&&b[3]==120):
            (!b[0]&&!b[1]&&!b[2]&&!b[3]);
        CHECK(SUCCEEDED(copy.p->UnlockRect()));
        CHECK(ok);
        return 0;
    };
    CHECK(!test(50,false,1,false,false));
    CHECK(!test(0,false,1,false,true));
    CHECK(!test(0,true,1,true,false));
    CHECK(!test(50,false,1,true,true));
    CHECK(!test(50,false,2,true,false));
    CHECK(!test(81,false,1,true,false));
    ctx.glass.forget();
    CHECK(!test(50,false,1,true,false));
    CHECK(fill(visible.p,0,0,false)&&fill(raw.p,0,3,false));
    gpu_seed_runs::Context runs;
    gpu_initial_proof::Context initial;
    const bf2oe_region::Bounds clip{0,0,w,h};
    for(int scale:{0,-8,-50,10}){
        CHECK(SUCCEEDED(d->BeginScene()));
        auto seed=gpu_seed_runs::evaluate(d,runs,visible.p,w,h,w/2,h/2);
        auto result=gpu_initial_proof::evaluate(d,initial,visible.p,raw.p,seed,w,h,vp,2,scale,&clip,80,
            bf2oe_region::BoundaryPolicy::AutomaticClosedRim,false,nullptr,false,true);
        CHECK(SUCCEEDED(d->EndScene()));
        CHECK(result.restored&&result.outcome==gpu_initial_proof::Outcome::Accepted);
        CHECK(result.liveRows==(scale<=0));
        CHECK(result.compactReadbacks==(scale<=0?1u:2u));
        CHECK(result.compactReadbackBytes==(scale<=0?48u:80u));
        if(scale<=0)CHECK(!result.axisUploadBytes&&result.actualDivisor==1);
    }
    // Compare the omission bound with exact inverse pixel-center mapping.
    for(unsigned width=1;width<=101;++width)for(int shrink=1;shrink<=50;++shrink){
        unsigned hits=0;
        for(unsigned x=0;x<width;++x){
            const int exact=int(width)*(100-shrink)+(2*int(x)+1-int(width))*100;
            if(exact>=0&&exact<2*int(width)*(100-shrink))++hits;
        }
        bf2oe_region::Result box;
        box.bounds={1,1,width+1,width+1};
        box.area=width*width-hits*hits;
        CHECK(!gpu_initial_proof::live_rows_nonempty(box,clip,-shrink));
        box.area=width*width;
        CHECK(!gpu_initial_proof::live_rows_nonempty(box,{2,1,w,h},-shrink));
    }
    // A uniform scene isolates post coverage from zoom UV displacement.
    // Compare cached, live texture and live row compositors on the same aperture.
    {
        Ref<IDirect3DSurface9> target,read,maskSurface;
        Ref<IDirect3DTexture9> heat,mask;
        CHECK(SUCCEEDED(d->GetRenderTarget(0,target.out())));
        CHECK(SUCCEEDED(d->CreateOffscreenPlainSurface(w,h,p.BackBufferFormat,D3DPOOL_SYSTEMMEM,read.out(),nullptr)));
        CHECK(SUCCEEDED(d->CreateTexture(1,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,heat.out(),nullptr)));
        D3DLOCKED_RECT data{};
        CHECK(SUCCEEDED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,mask.out(),nullptr)));
        CHECK(SUCCEEDED(mask.p->GetSurfaceLevel(0,maskSurface.out())));
        RECT box{120,60,200,120};
        CHECK(SUCCEEDED(d->ColorFill(maskSurface.p,nullptr,0)));
        CHECK(SUCCEEDED(d->ColorFill(maskSurface.p,&box,0xff010000u)));
        CHECK(SUCCEEDED(d->BeginScene()));
        auto seed=gpu_seed_runs::evaluate(d,runs,visible.p,w,h,w/2,h/2);
        CHECK(SUCCEEDED(d->EndScene())&&seed.eligible);
        masked_zoom::Context compositor;
        std::vector<uint8_t> binary(w*h);
        for(unsigned y=60;y<120;++y)for(unsigned x=120;x<200;++x)binary[y*w+x]=1;
        for(int kind=0;kind<4;++kind)for(int effect=0;effect<4;++effect){
            CHECK(SUCCEEDED(heat.p->LockRect(0,&data,nullptr,0)));
            *static_cast<DWORD*>(data.pBits)=effect==3?0xba6200a3u:0xba0000a3u;
            CHECK(SUCCEEDED(heat.p->UnlockRect(0)));
            std::vector<DWORD> reference;
            for(int scale:{0,-40,40})for(unsigned transition:{0u,25u}){
                masked_zoom::Settings cfg{};
                cfg.centerX=159.5f;cfg.centerY=89.5f;cfg.spatialPercent=transition;
                cfg.thermal=effect==0;cfg.enemyHighlight=effect==1||effect==3;cfg.enemyColor=0xff0000;cfg.heat=heat.p;
                cfg.liveBounds=(kind==1||kind==2)?seed.bounds:nullptr;cfg.seedRows=kind==2;
                const float pad=scale*.01f;
                cfg.transitionBounds[0]=116-40*pad;cfg.transitionBounds[1]=56-30*pad;
                cfg.transitionBounds[2]=204+40*pad;cfg.transitionBounds[3]=124+30*pad;
                CHECK(SUCCEEDED(d->BeginScene()));
                CHECK(SUCCEEDED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff204060,1,0)));
                if(effect==2){
                    D3DRECT stripe{134,0,186,180};
                    CHECK(SUCCEEDED(d->Clear(1,&stripe,D3DCLEAR_TARGET,0xffd09070,1,0)));
                    cfg.ratio=2.f;
                }
                cfg.fallbackScale=scale;cfg.fallbackBounds={120,60,200,120};
                auto r=kind==3?masked_zoom::render(d,compositor,{w,h,binary.data(),binary.size()},
                    {target.p,nullptr,vp,true},cfg):masked_zoom::render_gpu_data(d,compositor,kind==2?seed.rows:mask.p,w,h,
                    {120,60,200,120},{target.p,nullptr,vp,true},cfg,scale,masked_zoom::FailPoint::none,nullptr);
                CHECK(SUCCEEDED(d->EndScene())&&r.drawn&&r.restored);
                CHECK(SUCCEEDED(d->GetRenderTargetData(target.p,read.p)));
                CHECK(SUCCEEDED(read.p->LockRect(&data,nullptr,D3DLOCK_READONLY)));
                std::vector<DWORD> output;
                for(unsigned y=0;y<h;++y){
                    auto row=reinterpret_cast<DWORD*>(static_cast<char*>(data.pBits)+y*data.Pitch);
                    for(unsigned x=0;x<w;++x)output.push_back(row[x]&0xffffff);
                }
                CHECK(SUCCEEDED(read.p->UnlockRect()));
                if(effect==2){
                    // Zoom responds to explicit inset/outset, while 0% uses native bounds.
                    if(!transition){
                        CHECK((output[90*w+128]!=0x204060)==(scale>=0));
                        CHECK((output[90*w+114]!=0x204060)==(scale>0));
                    }
                    continue;
                }
                CHECK(output[90*w+128]!=0x204060&&output[90*w+114]==0x204060);
                if(effect==3){
                    // Half strength red overlay leaves half the original blue.
                    const DWORD blue=output[90*w+160]&255;
                    CHECK(blue>=47&&blue<=49);
                }
                if(reference.empty())reference=output;
                CHECK(reference==output);
            }
        }
    }
    // GPU-only checks during cooldown cannot grant a lock. Only the test
    // reads the 3x1 target; the production compositor samples its middle.
    Ref<IDirect3DSurface9> proof;
    CHECK(SUCCEEDED(d->CreateOffscreenPlainSurface(3,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,proof.out(),nullptr)));
    for(int margin:{3,0}){
        CHECK(fill(raw.p,0,margin,false));
        CHECK(SUCCEEDED(d->BeginScene()));
        auto seed=gpu_seed_runs::evaluate(d,runs,visible.p,w,h,w/2,h/2);
        auto result=gpu_initial_proof::evaluate(d,initial,visible.p,raw.p,seed,w,h,vp,2,-8,&clip,80,
            bf2oe_region::BoundaryPolicy::AutomaticClosedRim,false,nullptr,false,true,true);
        CHECK(SUCCEEDED(d->EndScene()));
        CHECK(result.restored&&result.guardedBounds&&!result.compactReadbacks);
        CHECK(result.outcome!=gpu_initial_proof::Outcome::Accepted);
        Ref<IDirect3DSurface9> src;D3DLOCKED_RECT pixels{};
        CHECK(SUCCEEDED(result.guardedBounds->GetSurfaceLevel(0,src.out())));
        CHECK(SUCCEEDED(d->GetRenderTargetData(src.p,proof.p)));
        CHECK(SUCCEEDED(proof.p->LockRect(&pixels,nullptr,D3DLOCK_READONLY)));
        const auto* b=static_cast<float*>(pixels.pBits)+4;
        bool match=margin?(b[0]==120&&b[1]==60&&b[2]==200&&b[3]==120):(!b[0]&&!b[1]&&!b[2]&&!b[3]);
        CHECK(SUCCEEDED(proof.p->UnlockRect()));
        CHECK(match);
    }
    // Two previously validated index ranges alternate. The neighbour
    // crosses screen center, but must not steal the original pane.
    gpu_seed_runs::Context panes;
    for(unsigned i=0;i<10;i++){
        const int dx=-12*int(i/2);
        std::array<uint32_t,37> key{1,2,3,4,5};key[12]=100+18*(i%2);
        CHECK(fill(visible.p,dx,0,false));
        D3DLOCKED_RECT data{};
        CHECK(SUCCEEDED(visible.p->LockRect(0,&data,nullptr,0)));
        for(int y=60;y<120;y++){
            auto* row=reinterpret_cast<DWORD*>(static_cast<char*>(data.pBits)+y*data.Pitch);
            for(int x=206+dx;x<226+dx;x++)row[x]=0xff010000u;
        }
        CHECK(SUCCEEDED(visible.p->UnlockRect(0)));
        panes.committedKey={}; // lock changes at every sort
        const bool previous=panes.restore_sort(key,i);
        CHECK(previous==(i>=2));
        CHECK(SUCCEEDED(d->BeginScene()));
        auto captured=gpu_seed_runs::evaluate(d,panes,visible.p,w,h,w/2,h/2,previous,previous,80,false,false,true);
        CHECK(SUCCEEDED(d->EndScene()));
        CHECK(captured.eligible&&captured.restored);
        panes.commit(key);
        panes.sortHints[panes.committedSlot]={key,i};
        Ref<IDirect3DSurface9> out;
        CHECK(SUCCEEDED(captured.bounds->GetSurfaceLevel(0,out.out())));
        CHECK(SUCCEEDED(d->GetRenderTargetData(out.p,copy.p)));
        CHECK(SUCCEEDED(copy.p->LockRect(&data,nullptr,D3DLOCK_READONLY)));
        auto* bounds=static_cast<float*>(data.pBits);
        const bool matched=bounds[0]==120+dx&&bounds[2]==200+dx&&bounds[1]==60&&bounds[3]==120;
        CHECK(SUCCEEDED(copy.p->UnlockRect()));
        CHECK(matched);
    }
    for(int shape=0;shape<3;++shape){
        CHECK(fill(visible.p,0,0,shape==2));
        if(shape!=2){
            D3DLOCKED_RECT data{};
            CHECK(SUCCEEDED(visible.p->LockRect(0,&data,nullptr,0)));
            for(int y=60;y<120;++y){
                auto* row=reinterpret_cast<DWORD*>(static_cast<char*>(data.pBits)+y*data.Pitch);
                for(int x=shape==1&&y>=90?200:206;x<226;++x)row[x]=0xff010000u;
            }
            CHECK(SUCCEEDED(visible.p->UnlockRect(0)));
        }
        CHECK(SUCCEEDED(d->BeginScene()));
        auto result=gpu_summary::evaluate(d,ctx,visible.p,vp,false,80,nullptr,nullptr,nullptr,nullptr,0,false,false,false,true);
        CHECK(SUCCEEDED(d->EndScene()));
        CHECK(result.rowReadback&&result.splitRows==(shape==0)&&result.wholeRuns==(shape==1));
        CHECK(result.region.eligible_region()==(shape!=2));
    }
    const auto oldKey=panes.committedKey;
    panes.committedKey={};
    CHECK(!panes.restore_sort(oldKey,13));
    return 0;
}
#endif
