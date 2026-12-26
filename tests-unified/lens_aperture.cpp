// Test-only readback and independent reference. No game process or install.
#include "aperture_trial.hpp"
#include "ads_reticle_clip.hpp"
#include "model_optic_draw.hpp"
#include <cstdio>
#include <cmath>
#include <vector>
using coverage::Ref;
static FILE* logFile;
#define CHECK(x) do{if(!(x)){fprintf(logFile,"FAIL %d %s\n",__LINE__,#x);return __LINE__;}}while(false)
#include "model_optic_fixture.hpp"
#include "model_tube_fixture.hpp"
template<class Run> static void measure(IDirect3DDevice9* d,const char* path,Run run){
    Ref<IDirect3DQuery9> start,stop,rate,disjoint;
    const bool gpu=d->CreateQuery(D3DQUERYTYPE_TIMESTAMP,start.out())==S_OK&&
        d->CreateQuery(D3DQUERYTYPE_TIMESTAMP,stop.out())==S_OK&&
        d->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ,rate.out())==S_OK&&
        d->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT,disjoint.out())==S_OK;
    LARGE_INTEGER freq{},a{},b{};QueryPerformanceFrequency(&freq);
    std::vector<double> submit,elapsed;
    // Test-only fences are outside each CPU interval. Reject disjoint samples.
    auto read=[](IDirect3DQuery9* q,void* out,DWORD size){
        const DWORD tick=GetTickCount();
        do{
            HRESULT hr=q->GetData(out,size,D3DGETDATA_FLUSH);
            if(hr!=S_FALSE)return hr==S_OK;
            Sleep(0);
        }while(GetTickCount()-tick<1000);
        return false;
    };
    for(int i=0;i<24;++i){
        if(gpu&&(disjoint.p->Issue(D3DISSUE_BEGIN)!=S_OK||rate.p->Issue(D3DISSUE_END)!=S_OK||
                 start.p->Issue(D3DISSUE_END)!=S_OK))break;
        QueryPerformanceCounter(&a);
        bool ok=run();
        QueryPerformanceCounter(&b);
        if(gpu&&(stop.p->Issue(D3DISSUE_END)!=S_OK||disjoint.p->Issue(D3DISSUE_END)!=S_OK))break;
        if(!ok)break;
        if(i>=3)submit.push_back(1e6*(b.QuadPart-a.QuadPart)/freq.QuadPart);
        if(!gpu)continue;
        UINT64 hz=0,t0=0,t1=0;BOOL bad=TRUE;
        if(!read(disjoint.p,&bad,sizeof bad)||!read(rate.p,&hz,sizeof hz)||
           !read(start.p,&t0,sizeof t0)||!read(stop.p,&t1,sizeof t1))break;
        if(i>=3&&!bad&&hz&&t1>t0)elapsed.push_back(1e6*double(t1-t0)/double(hz));
    }
    for(auto p:{&submit,&elapsed}){
        std::sort(p->begin(),p->end());
        fprintf(logFile,"900p %s %s n=%u median_us=%.2f\n",path,p==&submit?"cpu":"gpu",
                unsigned(p->size()),p->empty()?-1.:(*p)[p->size()/2]);
    }
}
static int suite(IDirect3DDevice9* d,int w,int h){
    Ref<IDirect3DSurface9> color,ds,read,box,rows;
    CHECK(d->GetRenderTarget(0,color.out())==S_OK&&d->GetDepthStencilSurface(ds.out())==S_OK);
    D3DSURFACE_DESC desc{};CHECK(color.p->GetDesc(&desc)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(w,h,desc.Format,D3DPOOL_SYSTEMMEM,read.out(),nullptr)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,box.out(),nullptr)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(1,h,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,rows.out(),nullptr)==S_OK);
    bf2oe_aperture::Context c;
    masked_zoom::Context zoom;
    const D3DVIEWPORT9 vp{0,0,UINT(w),UINT(h),0,1};
    bf2oe_aperture::Input in{color.p,ds.p,vp,UINT(w/2),UINT(h/2),80};
    const bool haveModel=sampleGlass.role==bf2oe_model::Role::Curved;
    bf2oe_model::Pass modelPass;
    for(int kind=0;kind<(haveModel?25:15);++kind){
        bf2oe_model::Observation proof{};
        modelPass.retire();
        in.modelSeed=kind>=15;
        const bool hand=kind==19||kind==21||kind==22||kind==24;
        const int radius=kind>=19?h*14/100:kind>=15?h/9:kind==5?4:h/4;
        const int cx=kind>=19?w/2-(hand?h/15:0):kind>=15?w/2+(kind==15?-2:2)*radius:kind==6?radius:w/2+(kind==2?-radius/2:kind==1?radius*2/3:0);
        const int cy=h/2+(kind==1?radius/4:0);
        const bool circle=kind==0||kind==1||kind==9||kind==11||kind>=15;
        const bool accept=kind<=2||kind==9||kind==11||kind==12||kind==13||(kind>=15&&kind!=21&&kind!=22);
        const int half=kind==2?radius*4/3:radius;
        CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff181818,1,0)==S_OK);
        if(kind>=15)modelPass.boundary(d,S_OK);
        std::vector<D3DRECT> wall;
        std::vector<int> left(h),right(h);
        for(int y=0;y<h;++y){
            int dy=std::abs(y-cy);
            if(dy>radius+5)continue;
            if(dy>radius){wall.push_back({cx-half-6,y,cx+half+7,y+1});continue;}
            int a=circle?int(std::sqrt(double(radius*radius-dy*dy))):half;
            left[y]=cx-a;right[y]=cx+a+1;
            wall.push_back({cx-half-6,y,left[y],y+1});
            wall.push_back({right[y],y,cx+half+7,y+1});
        }
        if(kind!=4)CHECK(d->Clear(DWORD(wall.size()),wall.data(),D3DCLEAR_ZBUFFER,0,kind==13?.99995f:.3f,0)==S_OK);
        D3DRECT cut{cx+half,cy+7,cx+half+8,cy+8};
        if(kind==7)cut={cx+12,cy-radius-6,cx+13,cy-radius+1};
        if(kind==3||kind==7)CHECK(d->Clear(1,&cut,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        D3DRECT blocker{cx+12,cy+5,cx+15,cy+9};
        if(kind==8)CHECK(d->Clear(1,&blocker,D3DCLEAR_ZBUFFER,0,.1f,0)==S_OK);
        if(kind==14){
            D3DRECT bar{cx-1,cy-1,cx+2,cy+2};
            CHECK(d->Clear(1,&bar,D3DCLEAR_ZBUFFER,0,.1f,0)==S_OK);
        }
        const int thumb=radius/3;
        D3DRECT arm{cx-thumb,cy+radius/4,cx+thumb+1,cy+radius+6};
        if(hand)CHECK(d->Clear(1,&arm,D3DCLEAR_ZBUFFER,0,.05f,0)==S_OK);
        D3DRECT extra{cx+radius/2,cy+radius/3,cx+radius*2/3,cy+radius+6};
        if(kind==24)CHECK(d->Clear(1,&extra,D3DCLEAR_ZBUFFER,0,.05f,0)==S_OK);
        auto uncovered=[&](int x,int y){
            return (!hand||y<arm.y1||x<arm.x1||x>=arm.x2)&&
                   (kind!=24||y<extra.y1||x<extra.x1||x>=extra.x2);
        };
        if(kind==21){
            D3DRECT breach{cx-1,cy-radius-6,cx+2,cy-radius+1};
            CHECK(d->Clear(1,&breach,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        }
        D3DRECT mark{cx+radius/3,cy-3,cx+radius/3+4,cy+4};
        CHECK(d->Clear(1,&mark,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
        in.x=kind==6?cx:w/2;in.y=h/2;in.maxPercent=kind==10||kind==22?25:80;
        if(kind>=15){
            // Real local model, controlled camera and depth wall. The center
            // lies outside the aperture. Derive the seed only from the pose.
            auto& a=sampleGlass;
            const float z=h*.5f*a.rx/radius;
            bf2oe_sight::Matrix m{{{1,0,0},{0,1,0},{0,0,1},
                {(cx+.5f-w*.5f)*2*z/h-a.x,(h*.5f-cy-.5f)*2*z/h-a.y,z-a.z}}};
            const auto projected=bf2oe_model::project(a,m,float(h)/w,1,.01f,w,h);
            CHECK(projected.valid&&UINT(projected.x)==UINT(cx)&&UINT(projected.y)==UINT(cy));
            CHECK(!bf2oe_model::project(a,m,float(h)/w,1,z,w,h).valid);
            proof.selection.anchor=a;proof.width=w;proof.height=h;proof.pixel=projected;
            if(kind==17)proof.pixel.right=proof.pixel.left+.5f*radius;
            if(kind==18)proof.pixel.x+=.5f*radius;
            if(kind>=19){
                proof.selection.anchor.role=bf2oe_model::Role::Tube;
                proof.selection.anchor.paired=true;proof.selection.rings=1;
                auto wideTube=proof.selection.anchor;
                wideTube.rx*=16;wideTube.ry*=16;wideTube.rz=0;
                CHECK(bf2oe_model::project(wideTube,m,float(h)/w,1,.01f,w,h).valid);
                proof.pixel.left=cx-radius*1.62f;proof.pixel.right=cx+radius*1.62f;
                proof.pixel.top=cy-radius*1.62f;proof.pixel.bottom=cy+radius*1.62f;
                if(hand){proof.pixel.x-=radius*.25f;proof.pixel.y+=radius*.05f;}
                if(kind==23)proof.pixel.x+=radius+2;
            }
            in.x=UINT(proof.pixel.x);in.y=UINT(proof.pixel.y);
        }
        RECT clip{7,9,w-7,h-9};
        CHECK(d->SetVertexDeclaration(nullptr)==S_OK);
        CHECK(d->SetScissorRect(&clip)==S_OK);
        CHECK(d->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE)==S_OK);
        CHECK(d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE)==S_OK);
        CHECK(d->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESS)==S_OK);
        CHECK(d->BeginScene()==S_OK);
        if(kind==0||kind==7||kind==13){
            bf2oe_aperture::Trial trial{};
            bf2oe_fov_probe::Sample p{};p.ads=p.level=p.player=p.actor=p.weapon=p.zoom=1;
            trial.observe_clear(d,E_FAIL,true,false);CHECK(!trial.ready());
            trial.observe_clear(d,S_OK,false,false);CHECK(!trial.ready());
            Ref<IDirect3DSurface9> off;
            CHECK(d->CreateRenderTarget(w,h,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,off.out(),nullptr)==S_OK);
            CHECK(d->SetRenderTarget(0,off.p)==S_OK);
            trial.observe_clear(d,S_OK,true,false);CHECK(!trial.ready());
            auto intermediate=trial;
            intermediate.observe_clear(d,S_OK,true,true);CHECK(intermediate.ready());
            modelPass.boundary(d,S_OK);CHECK(!modelPass.ready());
            modelPass.boundary(d,S_OK,true);CHECK(modelPass.ready());
            const auto view=bf2oe_scene::Snapshot::read(d);
            CHECK(modelPass.owns(view));
            auto other=view;++other.bound.depth;CHECK(!modelPass.owns(other));
            modelPass.retire();CHECK(!modelPass.owns(view));
            CHECK(d->SetRenderTarget(0,color.p)==S_OK);
            trial.observe_clear(d,S_OK,true,kind==0);CHECK(trial.ready());
            CHECK(d->SetRenderTarget(0,off.p)==S_OK);
            trial.sample(d,p,80,1,"other");CHECK(!trial.attempted);
            CHECK(d->SetRenderTarget(0,color.p)==S_OK);
            p.ads=0;trial.sample(d,p,80,1,"hip");CHECK(!trial.attempted);
            p.ads=1;trial.sample(d,p,80,2,"fixture",nullptr,0,&c);
            CHECK(trial.read&&trial.restored&&trial.ordinal==2&&trial.verified==(kind==0));
            CHECK((trial.box[2]>0)==accept&&trial.withinExtent==accept);
            CHECK(!strcmp(trial.evidence(),accept?"geometry_only":"no_geometry"));
            if(accept){
                auto control=trial;
                control.note_reticle(d,p,bf2oe_hud_gui::GenericSide,17,17);
                CHECK(!strcmp(control.evidence(),"geometry_only"));
                trial.note_reticle(d,p,bf2oe_hud_gui::NativeAim,17,17);
                CHECK(!strcmp(trial.evidence(),"distinct_ads_hud"));
                trial.material="bound_glass_hint";
                CHECK(!strcmp(trial.evidence(),"bound_optic_and_hud"));
                control=trial;control.note_reticle(d,p,bf2oe_hud_gui::NativeAim,17,18);
                CHECK(!strcmp(control.evidence(),"conflicting_hud"));
                control=trial;control.observe_clear(d,S_OK,true,true);
                control.note_reticle(d,p,bf2oe_hud_gui::NativeAim,17,17);
                CHECK(control.hudMismatch);
                control=trial;CHECK(d->SetRenderTarget(0,off.p)==S_OK);
                control.note_reticle(d,p,bf2oe_hud_gui::NativeAim,17,17);
                CHECK(control.hudMismatch);
                CHECK(d->SetRenderTarget(0,color.p)==S_OK);
                auto moved=p;++moved.weapon;
                trial.note_reticle(d,moved,bf2oe_hud_gui::NativeAim,17,17);
                CHECK(!strcmp(trial.evidence(),"conflicting_hud"));
            }
            trial.sample(d,p,80,3,"duplicate");CHECK(trial.ordinal==2);
        }
        CHECK(d->SetScissorRect(&clip)==S_OK);
        in.locate=kind<15&&kind!=9;
        auto result=bf2oe_aperture::evaluate(d,c,in);
        fprintf(logFile,"%dx%d case=%d hr=%08lx restored=%d\n",w,h,kind,result.hr,result.restored);
        CHECK(result.hr==S_OK&&result.restored&&result.rows&&result.bounds);
        if(kind==19||kind==20||kind==21){
            bf2oe_aperture::Trial trial{};
            bf2oe_fov_probe::Sample p{};p.ads=p.level=p.player=p.actor=p.weapon=p.zoom=1;
            trial.observe_clear(d,S_OK,true,true);
            trial.sample(d,p,80,1,"model_fixture",[](bf2oe_model::Observation& out,
                const bf2oe_fov_probe::Sample&,uintptr_t ptr,unsigned,unsigned){
                    out=*reinterpret_cast<const bf2oe_model::Observation*>(ptr);
                },uintptr_t(&proof),&c);
            CHECK(trial.read&&trial.restored);
            fprintf(logFile,"surface aperture %d case %d %s\n",w,kind,trial.scanDirection);
            CHECK(!strcmp(trial.scanDirection,kind==19?"vertical_recovery":kind==20?"horizontal":"rejected"));
        }
        if(w==1600&&kind==9){
            measure(d,"fixed",[&](){return bf2oe_aperture::evaluate(d,c,in).bounds!=nullptr;});
            auto moving=in;moving.locate=true;
            fprintf(logFile,"900p search enabled\n");
            measure(d,"search",[&](){return bf2oe_aperture::evaluate(d,c,moving).bounds!=nullptr;});
            live_mask_capture::Context src,resolved;
            live_mask_bounds::Context reduction;
            CHECK(live_mask_capture::prepare(d,src,desc)==S_OK&&live_mask_capture::prepare(d,resolved,desc)==S_OK);
            RECT pane{680,350,920,550},second{1040,360,1240,540};
            CHECK(d->ColorFill(src.target.p,nullptr,0)==S_OK);
            CHECK(d->ColorFill(src.target.p,&pane,0xff010000)==S_OK);
            measure(d,"single_bounds",[&](){return live_mask_bounds::evaluate(d,reduction,src.texture.p,w,h).eligible;});
            CHECK(d->ColorFill(src.target.p,&pane,0x00ff0000)==S_OK&&d->ColorFill(src.target.p,&second,0x0000ff00)==S_OK);
            CHECK(live_mask_bounds::evaluate(d,reduction,src.texture.p,w,h,2,80,false,resolved.target.p).eligible);
            measure(d,"multi_bounds_resolve",[&](){return live_mask_bounds::evaluate(d,reduction,src.texture.p,w,h,2,80,true,resolved.target.p).eligible;});
        }
        Ref<IDirect3DVertexDeclaration9> declaration;
        CHECK(d->GetVertexDeclaration(declaration.out())==S_OK&&!declaration.p);
        DWORD z=0;CHECK(d->GetRenderState(D3DRS_ZWRITEENABLE,&z)==S_OK&&z==TRUE);
        CHECK(d->GetRenderState(D3DRS_ZFUNC,&z)==S_OK&&z==D3DCMP_LESS);
        Ref<IDirect3DSurface9> a,b;
        CHECK(d->GetRenderTarget(0,a.out())==S_OK&&a.p==color.p);
        CHECK(d->GetDepthStencilSurface(b.out())==S_OK&&b.p==ds.p);
        RECT saved{};
        CHECK(d->GetScissorRect(&saved)==S_OK&&EqualRect(&clip,&saved));
        CHECK(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&z)==S_OK&&z==TRUE);
        CHECK(d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE)==S_OK);
        masked_zoom::Settings settings{};
        settings.centerX=float(cx);settings.centerY=float(cy);settings.ratio=1.5f;settings.spatialPercent=0;
        settings.liveBounds=result.bounds;settings.seedRows=true;
        const masked_zoom::Domain domain{color.p,ds.p,vp,true};
        if(kind>=15){
            auto wrong=proof;wrong.selection.anchor.role=bf2oe_model::Role::Flat;
            CHECK(!modelPass.draw(d,wrong,80).ready);
            const auto pilot=modelPass.draw(d,proof,in.maxPercent);
            CHECK(pilot.ready&&pilot.restored&&pilot.hr==S_OK&&pilot.rows);
            CHECK(!modelPass.draw(d,proof,in.maxPercent).ready);
            settings.centerX=w*.5f-.5f;settings.centerY=h*.5f-.5f;
            settings.liveBounds=pilot.bounds;settings.spatialPercent=25;
            auto applied=masked_zoom::render_gpu_data(d,zoom,pilot.pixels,w,h,{0,0,UINT(w),UINT(h)},domain,settings,0,masked_zoom::FailPoint::none,nullptr);
            CHECK(applied.drawn&&applied.restored);
        }else{
            auto composite=masked_zoom::render_gpu_data(d,zoom,result.rows,w,h,{0,0,UINT(w),UINT(h)},domain,settings,0,masked_zoom::FailPoint::none,nullptr);
            CHECK(composite.drawn&&composite.restored);
        }
        CHECK(d->EndScene()==S_OK);
        CHECK(d->GetRenderTargetData(c.bounds.rt.p,box.p)==S_OK);
        D3DLOCKED_RECT lock{};
        CHECK(box.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        auto v=(float*)lock.pBits;
        fprintf(logFile,"box=%g,%g,%g,%g\n",v[0],v[1],v[2],v[3]);
        if(hand&&accept){
            const int reach=int(std::sqrt(double(radius*radius-(thumb+1)*(thumb+1))));
            CHECK(v[0]==cx-radius&&v[1]==cy-radius&&v[2]==cx+radius+1&&v[3]==cy+reach+1);
        }else if(accept)CHECK(v[0]==cx-half&&v[1]==cy-radius&&v[2]==cx+half+1&&v[3]==cy+radius+1);
        else CHECK(v[0]==0&&v[1]==0&&v[2]==0&&v[3]==0);
        CHECK(box.p->UnlockRect()==S_OK);
        CHECK(d->GetRenderTargetData(c.checked.rt.p,rows.p)==S_OK);
        CHECK(rows.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        if(accept){
            const bool columns=((float*)lock.pBits)[2]>1.5f;
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                const int k=columns?x-(cx-half):y;
                if(k<0||k>=h)continue;
                const auto r=(float*)((BYTE*)lock.pBits+k*lock.Pitch);
                const int pos=columns?y:x;
                const bool expected=x>=left[y]&&x<right[y]&&uncovered(x,y);
                CHECK((pos>=r[0]&&pos<r[1])==expected);
            }
        }
        CHECK(rows.p->UnlockRect()==S_OK);
        CHECK(d->GetRenderTargetData(color.p,read.p)==S_OK);
        CHECK(read.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        int changed=0;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const auto pixel=((DWORD*)((BYTE*)lock.pBits+y*lock.Pitch))[x]&0xffffff;
            const auto expected=x>=mark.x1&&x<mark.x2&&y>=mark.y1&&y<mark.y2?0xeeeeeeu:0x181818u;
            if(pixel!=expected){++changed;CHECK(accept&&x>=left[y]&&x<right[y]);CHECK(uncovered(x,y));}
        }
        CHECK(read.p->UnlockRect()==S_OK);
        CHECK(accept==(changed>0));
        if(hand&&accept){
            // Reuse the exact verified mask. A solid color over the entire HUD
            // scratch makes every leaked, missing or occluded pixel observable.
            bf2oe_reticle_clip::Context hud;
            CHECK(d->BeginScene()==S_OK);
            CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff101010,1,0)==S_OK);
            CHECK(hud.publish(d,{},1,w,h,vp,80,{},result.rows,result.bounds,true,{}));
            bool copied=false;
            CHECK(hud.draw(d,[&](){return d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff00ff00,1,0);},&copied)==S_OK&&copied);
            CHECK(d->EndScene()==S_OK);
            CHECK(d->GetRenderTargetData(color.p,read.p)==S_OK);
            CHECK(read.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
            unsigned seen=0;
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                const bool visible=x>=left[y]&&x<right[y]&&uncovered(x,y);
                const auto pixel=((DWORD*)((BYTE*)lock.pBits+y*lock.Pitch))[x]&0xffffff;
                CHECK(pixel==(visible?0x00ff00u:0x101010u));
                seen+=visible;
            }
            CHECK(read.p->UnlockRect()==S_OK);
            fprintf(logFile,"surface occluded %d x %d verified=%u\n",w,h,seen);
        }
        auto wrong=in;wrong.depth=nullptr;CHECK(!bf2oe_aperture::evaluate(d,c,wrong).bounds);
        wrong=in;wrong.color=read.p;CHECK(!bf2oe_aperture::evaluate(d,c,wrong).rows);
        wrong=in;wrong.view.X=1;CHECK(!bf2oe_aperture::evaluate(d,c,wrong).bounds);
    }
    modelPass.reset();
    in.modelSeed=false;
    if(w==1600&&GetFileAttributesW(L"replay.bin")!=INVALID_FILE_ATTRIBUTES){
        FILE* input=fopen("replay.bin","rb");CHECK(input);
        std::vector<BYTE> expected(w*h);
        for(unsigned index=0;index<12;++index){
            unsigned record[3]{};
            CHECK(fread(record,sizeof record,1,input)==1&&record[0]<=UINT(w*h));
            std::vector<D3DRECT> walls(record[0]);
            CHECK(fread(walls.data(),sizeof(D3DRECT),walls.size(),input)==walls.size());
            CHECK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
            CHECK(d->Clear(UINT(walls.size()),walls.data(),D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
            for(int center=0;center<2;++center){
                CHECK(fread(expected.data(),1,expected.size(),input)==expected.size());
                in.locate=center!=0;in.x=center?800:record[1];in.y=center?450:record[2];in.maxPercent=80;
                CHECK(d->BeginScene()==S_OK);
                if(center){
                    bf2oe_aperture::Trial probe{};
                    bf2oe_fov_probe::Sample p{};p.ads=p.level=p.player=p.actor=p.weapon=p.zoom=1;
                    probe.observe_clear(d,S_OK,true,false);
                    probe.sample(d,p,80,2,"replay");
                    CHECK(probe.read&&!probe.withinExtent&&!probe.verified);
                    const bool closed=std::find(expected.begin(),expected.end(),BYTE(1))!=expected.end();
                    CHECK(!strcmp(probe.status,closed?"closed_over_limit":"no_certified_hole"));
                    auto limited=bf2oe_aperture::evaluate(d,c,in);
                    CHECK(limited.hr==S_OK&&limited.restored);
                    CHECK(d->GetRenderTargetData(c.bounds.rt.p,box.p)==S_OK);
                    D3DLOCKED_RECT limitedData{};
                    CHECK(box.p->LockRect(&limitedData,nullptr,D3DLOCK_READONLY)==S_OK);
                    const auto edge=(float*)limitedData.pBits;
                    CHECK(!edge[0]&&!edge[1]&&!edge[2]&&!edge[3]);
                    CHECK(box.p->UnlockRect()==S_OK);
                }
                auto r=bf2oe_aperture::evaluate(d,c,in,bf2oe_aperture::Purpose::DiagnosticOnly);
                CHECK(r.restored&&r.hr==S_OK&&r.bounds);
                CHECK(d->EndScene()==S_OK);
                CHECK(d->GetRenderTargetData(c.bounds.rt.p,box.p)==S_OK);
                D3DLOCKED_RECT data{};
                CHECK(box.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
                float extent[4];memcpy(extent,data.pBits,sizeof extent);
                CHECK(box.p->UnlockRect()==S_OK);
                CHECK(d->GetRenderTargetData(c.checked.rt.p,rows.p)==S_OK);
                CHECK(rows.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
                unsigned missing=0,excess=0;
                for(int y=0;y<h;++y){
                    auto row=(float*)((BYTE*)data.pBits+y*data.Pitch);
                    for(int x=0;x<w;++x){
                        bool actual=y>=extent[1]&&y<extent[3]&&x>=extent[0]&&x<extent[2];
                        if(actual&&static_cast<float*>(data.pBits)[2]>1.5f){
                            auto column=(float*)((BYTE*)data.pBits+(x-int(extent[0]))*data.Pitch);
                            actual=y>=column[0]&&y<column[1];
                        }else actual=actual&&x>=row[0]&&x<row[1];
                        bool ref=expected[y*w+x]!=0;
                        missing+=ref&&!actual;excess+=actual&&!ref;
                    }
                }
                CHECK(rows.p->UnlockRect()==S_OK);
                fprintf(logFile,"replay %u center=%d missing=%u excess=%u\n",index,center,missing,excess);
                CHECK(!missing&&!excess);
            }
        }
        fclose(input);
    }
    c.reset();return 0;
}
static int wide_suite(IDirect3DDevice9* d,UINT w,UINT h){
    constexpr DWORD sceneColor=0xff303030u;
    const DWORD sceneRgb=sceneColor&0xffffffu;
    const LONG x=LONG(w/2),y=LONG(h/2),r=192;
    const RECT lens{x-r,y-r,x+r,y+r};
    const D3DRECT walls[]={{lens.left-4,lens.top-4,lens.right+4,lens.top},
        {lens.left-4,lens.bottom,lens.right+4,lens.bottom+4},
        {lens.left-4,lens.top,lens.left,lens.bottom},
        {lens.right,lens.top,lens.right+4,lens.bottom}};

    Ref<IDirect3DSurface9> color,depth,pixels,heatSurface,readBound;
    Ref<IDirect3DTexture9> heat;
    CHECK(d->GetRenderTarget(0,color.out())==S_OK&&d->GetDepthStencilSurface(depth.out())==S_OK);
    D3DSURFACE_DESC desc{};
    CHECK(color.p->GetDesc(&desc)==S_OK&&desc.Width==w&&desc.Height==h&&desc.MultiSampleType==D3DMULTISAMPLE_NONE);
    CHECK(d->CreateOffscreenPlainSurface(w,h,desc.Format,D3DPOOL_SYSTEMMEM,pixels.out(),nullptr)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,readBound.out(),nullptr)==S_OK);
    CHECK(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,heat.out(),nullptr)==S_OK);
    CHECK(heat.p->GetSurfaceLevel(0,heatSurface.out())==S_OK);
    CHECK(d->ColorFill(heatSurface.p,nullptr,0xff000000)==S_OK);
    CHECK(d->ColorFill(heatSurface.p,&lens,0xffc40000)==S_OK);

    bf2oe_model::Pass pass;
    masked_zoom::Context zoom;
    live_mask_capture::Context live;
    live_mask_bounds::Context bounds;
    CHECK(pass.prepare(d,color.p,zoom,&live,&bounds)==S_OK);
    CHECK(live.width==w&&live.height==h&&pass.geometry.width==w&&pass.geometry.height==h);
    CHECK(d->ColorFill(live.target.p,nullptr,0)==S_OK);
    CHECK(d->ColorFill(live.target.p,&lens,0xff010000)==S_OK);
    const D3DVIEWPORT9 viewport{0,0,w,h,0,1};
    const masked_zoom::Domain domain{color.p,depth.p,viewport,true};
    const bf2oe_region::Bounds rect{UINT(lens.left),UINT(lens.top),UINT(lens.right),UINT(lens.bottom)};
    const bf2oe_aperture::Input in{color.p,depth.p,viewport,UINT(x),UINT(y),80};
    const auto verifyBounds=[&](IDirect3DTexture9* texture){
        Ref<IDirect3DSurface9> result;
        CHECK(texture&&texture->GetSurfaceLevel(0,result.out())==S_OK);
        CHECK(d->GetRenderTargetData(result.p,readBound.p)==S_OK);
        D3DLOCKED_RECT lock{};
        CHECK(readBound.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        const auto* actual=static_cast<const float*>(lock.pBits);
        const bool exact=actual[0]==lens.left&&actual[1]==lens.top&&actual[2]==lens.right&&actual[3]==lens.bottom;
        CHECK(readBound.p->UnlockRect()==S_OK);
        CHECK(exact);
        return 0;
    };
    for(bool seedRows:{true,false}){
        CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,sceneColor,1,0)==S_OK);
        CHECK(d->Clear(UINT(std::size(walls)),walls,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
        CHECK(d->BeginScene()==S_OK);
        IDirect3DTexture9 *mask=nullptr,*edge=nullptr;
        if(seedRows){
            const auto aperture=bf2oe_aperture::evaluate(d,pass.geometry,in);
            CHECK(aperture.hr==S_OK&&aperture.restored&&aperture.rows&&aperture.bounds);
            mask=aperture.rows;edge=aperture.bounds;
        }else{
            const auto scaled=live_mask_bounds::evaluate(d,bounds,live.texture.p,w,h);
            CHECK(scaled.hr==S_OK&&scaled.restored&&scaled.eligible&&scaled.texture);
            mask=live.texture.p;edge=scaled.texture;
        }
        masked_zoom::Settings settings{};
        settings.centerX=float(x);
        settings.centerY=float(y);
        settings.ratio=seedRows?1.5f:1.f;
        settings.seedRows=seedRows;
        settings.liveBounds=edge;
        settings.spatialPercent=25;
        settings.heat=heat.p;
        settings.thermal=seedRows;
        settings.enemyHighlight=!seedRows;
        settings.enemyColor=0x00ff2700u;
        const auto result=masked_zoom::render_gpu_data(d,zoom,mask,w,h,rect,domain,settings,0,
            masked_zoom::FailPoint::none,nullptr);
        CHECK(result.hr==S_OK&&result.drawn&&result.restored);
        CHECK(d->EndScene()==S_OK);
        CHECK(verifyBounds(edge)==0);
        CHECK(d->GetRenderTargetData(color.p,pixels.p)==S_OK);
        D3DLOCKED_RECT lock{};
        CHECK(pixels.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        unsigned inside=0,outside=0;
        for(UINT row=0;row<h;++row){
            const auto* colors=reinterpret_cast<const DWORD*>(
                static_cast<const BYTE*>(lock.pBits)+std::size_t(row)*lock.Pitch);
            for(UINT col=0;col<w;++col){
                if((colors[col]&0xffffffu)==sceneRgb)continue;
                if(LONG(row)>=lens.top&&LONG(row)<lens.bottom&&LONG(col)>=lens.left&&LONG(col)<lens.right)
                    ++inside;
                else
                    ++outside;
            }
        }
        CHECK(pixels.p->UnlockRect()==S_OK);
        fprintf(logFile,"wide %ux%u %s ratio=%.1f inside=%u outside=%u\n",w,h,
            seedRows?"float4-rows thermal":"BGRA8-live highlight",settings.ratio,inside,outside);
        CHECK(inside!=0&&outside==0);
    }

    auto excessive=desc;excessive.Width=8192;
    CHECK(pass.geometry.prepare(d,excessive.Width,h)==D3DERR_NOTAVAILABLE);
    CHECK(live_mask_capture::prepare(d,live,excessive)==D3DERR_NOTAVAILABLE);
    CHECK(live_mask_bounds::prepare(d,bounds,excessive.Width,h).hr==D3DERR_NOTAVAILABLE);
    const D3DSURFACE_DESC oneRow{D3DFMT_A32B32G32R32F,D3DRTYPE_SURFACE,0,D3DPOOL_DEFAULT,
        D3DMULTISAMPLE_NONE,0,1,h};
    const auto* original=zoom.gpu.scene.p;
    HRESULT reason=S_OK;
    CHECK(!zoom.gpu.prepare_surfaces(d,excessive,oneRow,1,[&](HRESULT hr,const char*){
        reason=hr;return SUCCEEDED(hr);
    }));
    CHECK(reason==D3DERR_NOTAVAILABLE&&zoom.gpu.scene.p==original);
    return 0;
}
#ifdef TEST_MODEL_BINDING
extern "C" int model_binding(IDirect3D9*,IDirect3DDevice9*,const bf2oe_model::Anchor&,const bf2oe_model::Anchor&,const bf2oe_model::Anchor&,FILE*);
#endif
int thermal_native_capture(IDirect3D9*,HWND,FILE*);
extern "C" void __stdcall Run(HWND,HINSTANCE,char*,int){
    logFile=fopen("report.txt","w");setvbuf(logFile,nullptr,_IONBF,0);
    if(models()||tubes())return;
    auto window=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,320,240,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    auto dll=LoadLibraryW(GetFileAttributesW(L"backend.dll")==INVALID_FILE_ATTRIBUTES?L"d3d9.dll":L".\\backend.dll");
    auto create=(IDirect3D9*(WINAPI*)(UINT))GetProcAddress(dll,"Direct3DCreate9");
    Ref<IDirect3D9> api;api.p=create?create(D3D_SDK_VERSION):nullptr;
    if(!api.p||!window){fprintf(logFile,"no device factory\n");return;}
    const auto heat=thermal_native_capture(api.p,window,logFile);
    if(heat){fprintf(logFile,"native heat fixture line=%d\n",heat);return;}
    Ref<IDirect3DDevice9> dev;
    for(int width:{320,1600}){
        D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.hDeviceWindow=window;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        pp.BackBufferWidth=width;pp.BackBufferHeight=width==320?240:900;
        pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D24S8;
        HRESULT hr=dev.p?dev.p->Reset(&pp):api.p->CreateDevice(0,D3DDEVTYPE_HAL,window,
            D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,dev.out());
        fprintf(logFile,"device=%08lx\n",hr);
        if(FAILED(hr)||suite(dev.p,width,pp.BackBufferHeight))return;
#ifdef TEST_MODEL_BINDING
        if(width==320){
            const auto line=model_binding(api.p,dev.p,sampleGlass,sampleTube,sampleRing,logFile);
            fprintf(logFile,"binding result=%d\n",line);
            if(line)return;
        }
#endif
    }
    for(const auto w:{3440u,3840u}){
        const UINT h=w==3440?1440u:2160u;
        D3DPRESENT_PARAMETERS pp{};
        pp.Windowed=TRUE;pp.hDeviceWindow=window;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        pp.BackBufferWidth=w;pp.BackBufferHeight=h;
        pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D24S8;
        if(FAILED(dev.p->Reset(&pp))||wide_suite(dev.p,w,h))return;
    }
    dev.reset();api.reset();DestroyWindow(window);
    fprintf(logFile,"PASS\n");fclose(logFile);
}
