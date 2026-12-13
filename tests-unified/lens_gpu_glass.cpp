// Standalone D3D9 HAL fixture. Use the same freshly compiled shaders as
// the lens component and link d3d9.lib, user32.lib. Readback is test-only.
#include "gpu_summary.hpp"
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
int main(){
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
    for(int scale:{-8,-50,10}){
        CHECK(SUCCEEDED(d->BeginScene()));
        auto seed=gpu_seed_runs::evaluate(d,runs,visible.p,w,h,w/2,h/2);
        auto result=gpu_initial_proof::evaluate(d,initial,visible.p,raw.p,seed,w,h,vp,2,scale,&clip,80,
            bf2oe_region::BoundaryPolicy::AutomaticClosedRim,false,nullptr,false,true);
        CHECK(SUCCEEDED(d->EndScene()));
        CHECK(result.restored&&result.outcome==gpu_initial_proof::Outcome::Accepted);
        CHECK(result.liveRows==(scale<0));
        CHECK(result.compactReadbacks==(scale<0?1u:2u));
        CHECK(result.compactReadbackBytes==(scale<0?48u:80u));
        if(scale<0)CHECK(!result.axisUploadBytes);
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
        CHECK(SUCCEEDED(heat.p->LockRect(0,&data,nullptr,0)));
        *static_cast<DWORD*>(data.pBits)=0xffffffff;
        CHECK(SUCCEEDED(heat.p->UnlockRect(0)));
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
        for(int kind=0;kind<4;++kind)for(int effect=0;effect<3;++effect){
            std::vector<DWORD> reference;
            for(int scale:{0,-40,40})for(unsigned transition:{0u,25u}){
                masked_zoom::Settings cfg{};
                cfg.centerX=159.5f;cfg.centerY=89.5f;cfg.spatialPercent=transition;
                cfg.thermal=effect==0;cfg.enemyHighlight=effect==1;cfg.enemyColor=0xff0000;cfg.heat=heat.p;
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
