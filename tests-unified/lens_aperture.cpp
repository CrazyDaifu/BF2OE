// Test-only readback and independent reference. No game process or install.
#include "aperture_trial.hpp"
#include "ads_reticle_clip.hpp"
#include "model_optic_draw.hpp"
#include "lens_summary.hpp"
#include <cstdio>
#include <cmath>
#include <vector>
using coverage::Ref;
static FILE* logFile;
#define CHECK(x) do{if(!(x)){fprintf(logFile,"FAIL %d %s\n",__LINE__,#x);return __LINE__;}}while(false)
#include "lens_connected_fixture.hpp"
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
    // Identical wide opening: projected frame evidence can qualify
    // it, but a depth-only slit cannot promote itself.
    for(unsigned seeded=0;seeded<=1;++seeded){
        int x=w/2,y=h/2,ry=h/9,rx=ry*27/10;
        D3DRECT rim{x-rx,y-ry,x+rx,y+ry};
        CHECK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,.2f,0)==S_OK);
        CHECK(d->Clear(1,&rim,D3DCLEAR_ZBUFFER,0,1.f,0)==S_OK);
        auto window=in;window.modelSeed=seeded!=0;window.locate=true;
        CHECK(d->BeginScene()==S_OK);
        auto mask=bf2oe_aperture::evaluate(d,c,window);
        CHECK(mask.restored&&mask.bounds&&d->EndScene()==S_OK);
        CHECK(d->GetRenderTargetData(c.bounds.rt.p,box.p)==S_OK);
        D3DLOCKED_RECT data{};CHECK(box.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
        const auto* b=static_cast<float*>(data.pBits);
        CHECK(seeded?(b[0]==x-rx&&b[2]==x+rx&&b[1]==y-ry&&b[3]==y+ry):b[2]==0);
        CHECK(box.p->UnlockRect()==S_OK);
    }
    // A real 2D cross splits the aperture into plausible closed parts.
    // A large offset three-dimensional sight can share one edge coordinate.
    for(int k=0;k<12;++k){
        const int x=w/2,y=h/2,r=h*(k==0?30:36)/100;
        bool offset=k==5,thick=k==6,normal=k==7||k==11;
        const int gap=thick?h/12:k==4?1:2;
        CHECK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,offset?1.f:.2f,0)==S_OK);
        D3DRECT pane{x-(thick?r/2:r),y-r,x+(thick?r/2:r),y+r};
        if(offset){
            D3DRECT rim[]={{x-r-2,y-r-2,x+r+2,y-r},{x-r-2,y-r,x-r,y},
                           {x+r,y-r,x+r+2,y},{x-r-2,y-gap,x+r+2,y}};
            CHECK(d->Clear(4,rim,D3DCLEAR_ZBUFFER,0,.2f,0)==S_OK);
        }else{
            if(k>=9){
                std::vector<D3DRECT> circle;
                for(int j=-r;j<=r;++j){
                    const int dx=int(std::sqrt(double(r*r-j*j)));
                    circle.push_back({x-dx,y+j,x+dx+1,y+j+1});
                }
                CHECK(d->Clear(UINT(circle.size()),circle.data(),D3DCLEAR_ZBUFFER,0,1.f,0)==S_OK);
            }else CHECK(d->Clear(1,&pane,D3DCLEAR_ZBUFFER,0,1.f,0)==S_OK);
            D3DRECT hor{x-r,y-gap,x+r,y+gap},vert{x-gap,y-r,x+gap,y+r};
            if(!normal&&k!=3)CHECK(d->Clear(1,&hor,D3DCLEAR_ZBUFFER,0,.2f,0)==S_OK);
            if(k==0||k==1||k==3||k==4||k==8||k==9)CHECK(d->Clear(1,&vert,D3DCLEAR_ZBUFFER,0,.2f,0)==S_OK);
            if(k==8){
                D3DRECT island{x+r/4,y-r/3,x+r/3,y-r/4};
                CHECK(d->Clear(1,&island,D3DCLEAR_ZBUFFER,0,.2f,0)==S_OK);
            }
        }
        auto scope=in;
        scope.locate=true;scope.modelSeed=k!=0&&k!=9;
        if(scope.modelSeed){
            scope.x=k==1?x-r/2:(k==3||k==4||k==8?x+r/2:x);
            scope.y=k==3||normal?y:y-r/2;
        }
        CHECK(d->BeginScene()==S_OK);
        auto result=bf2oe_aperture::evaluate(d,c,scope);
        if(k==0){
            bf2oe_aperture::Trial trial{};
            bf2oe_fov_probe::Sample p{};p.ads=p.level=p.player=p.actor=p.weapon=p.zoom=1;
            trial.observe_clear(d,S_OK,true,true);
            trial.sample(d,p,80,1,"screen_split",nullptr,0,&c);
            fprintf(logFile,"surface cross F7 %d status=%s\n",w,trial.status);
            CHECK(trial.read&&!trial.withinExtent&&!strcmp(trial.status,"screen_divider"));
        }
        CHECK(result.restored&&result.bounds&&d->EndScene()==S_OK);
        CHECK(d->GetRenderTargetData(c.bounds.rt.p,box.p)==S_OK);
        D3DLOCKED_RECT q{};CHECK(box.p->LockRect(&q,nullptr,D3DLOCK_READONLY)==S_OK);
        const auto p=(float*)q.pBits;const bool visible=p[2]>p[0];
        fprintf(logFile,"surface cross %d case %d box=%g,%g,%g,%g\n",w,k,p[0],p[1],p[2],p[3]);
        CHECK(box.p->UnlockRect()==S_OK);
        CHECK(visible==(offset||thick||normal));
    }
    if(w==320){
        CHECK(connected_fixture(d,w,h)==0);
        // Two independent filled optical windows with a separate vertex
        // allocation can share vertex counts but never draw ranges.
        using namespace bf2oe_model;
        Borrowed model{};model.stride=48;model.count=1;
        model.vcount=34;model.icount=96;model.lod[0].n=2;
        BYTE vb[34*48]{};WORD ib[96]{};
        model.vb=vb;model.ib=(const Byte*)ib;
        for(unsigned m=0;m<2;++m){
            model.lod[0].segments[m]={17*m,48*m,17,16,1};
            Point center{m?.06f:0.f,.08f,m?.001f:0.f};
            memcpy(vb+17*m*48,&center,sizeof center);
            for(unsigned j=0;j<16;++j){
                float theta=.3926990817f*j;
                Point p{center.x+.015f*std::cos(theta),center.y+.015f*std::sin(theta),0};
                memcpy(vb+(17*m+j+1)*48,&p,sizeof p);
                ib[48*m+3*j+1]=WORD(j+1);ib[48*m+3*j+2]=WORD((j+1)%16+1);
            }
        }
        auto found=bf2oe_model::select(model,0);
        CHECK(!found.unique()&&found.guideCount==2&&found.guides[0].filled&&found.guides[1].filled);
        CHECK(found.guide_for(17,17,16)&&found.anchor.slot==1);
        std::swap(model.lod[0].segments[0],model.lod[0].segments[1]);
        found=bf2oe_model::select(model,0);
        CHECK(found.guide_for(17,17,16)&&found.anchor.slot==0);
        auto axis=found.anchor;axis.axisX=.01f;axis.axisY=-.005f;axis.quality=.9f;
        axis.x=axis.y=axis.z=0;
        Matrix facing{{{1,0,0},{0,1,0},{0,0,1},{0,0,.24f}}};
        auto front=bf2oe_model::project(axis,facing,.75f,1,.01f,320,240);
        CHECK(front.valid&&std::fabs(front.x-165)<.001f&&std::fabs(front.y-122.5f)<.001f);
        axis.tiltX=.5f;
        auto oblique=bf2oe_model::project(axis,facing,.75f,1,.01f,320,240);
        CHECK(oblique.valid&&oblique.facing<front.facing);
        fprintf(logFile,"surface flat+curved selection PASS\n");
    }
    if(w==1600){
        // A narrow optical window walking through fractional raster phases.
        // A 72-pixel projected support panel must not replace the 62-pixel opening.
        live_mask_capture::Context hint;
        CHECK(live_mask_capture::prepare(d,hint,desc)==S_OK);
        for(int frame=0;frame<96;++frame){
            const bool pure=frame>=48;
            const float theta=frame*.31f;
            float cx=800.0f+34*std::sin(theta)+.37f,cy=450.0f+9*std::sin(theta*2)+.15f;
            if(frame==0){cx=802.734f;cy=450.034f;}
            if(frame==1){cx=812.673f;cy=453.141f;}
            if(pure)cx=800.37f+24*std::sin(theta);
            const int px=int(cx),py=int(cy);
            std::vector<D3DRECT> wall;
            std::vector<int> left(h),right(h);
            for(int y=py-40;y<=py+40;++y){
                const float dy=y+.5f-cy;
                if(std::fabs(dy)>=30.65f){wall.push_back({px-42,y,px+43,y+1});continue;}
                const float dx=std::sqrt(30.65f*30.65f-dy*dy);
                left[y]=int(std::ceil(cx-dx-.5f));right[y]=int(std::floor(cx+dx-.5f))+1;
                wall.push_back({px-42,y,left[y],y+1});wall.push_back({right[y],y,px+43,y+1});
            }
            CHECK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
            CHECK(d->Clear(UINT(wall.size()),wall.data(),D3DCLEAR_ZBUFFER,0,.2f,0)==S_OK);
            // Walk through alternating unobstructed and split scanlines.
            const bool split=pure&&frame%3!=0;
            D3DRECT obstruction{px-2,py-2,px+2,py+2};
            if(split)CHECK(d->Clear(1,&obstruction,D3DCLEAR_ZBUFFER,0,.1f,0)==S_OK);
            RECT panel{px-36,py-36,px+36,py+36};
            CHECK(d->ColorFill(hint.target.p,nullptr,0)==S_OK);
            const int channel=frame%4;
            const DWORD bits[]={0x00ff0000,0x0000ff00,0x000000ff,0xff000000};
            CHECK(d->ColorFill(hint.target.p,&panel,bits[channel])==S_OK);
            bf2oe_aperture::Guides g{};
            g.count=channel+1;
            for(int i=0;i<=channel;++i){
                g.point[i][0]=i==channel?float(px):900.f+50*i;
                g.point[i][1]=i==channel?float(py):420.f;
                g.point[i][2]=72;g.point[i][3]=float(i+1);
            }
            auto moving=in;moving.support=hint.texture.p;moving.guides=&g;moving.locate=true;
            moving.x=px;moving.y=py;
            if(pure){moving=in;moving.locate=true;}
            CHECK(d->BeginScene()==S_OK);
            if(frame==0||frame==3){
                auto fixed=moving;fixed.guides=nullptr;
                measure(d,"walking_fixed",[&](){return bf2oe_aperture::evaluate(d,c,fixed).bounds!=nullptr;});
                measure(d,frame?"walking_multi":"walking_local",[&](){return bf2oe_aperture::evaluate(d,c,moving).bounds!=nullptr;});
            }
            auto result=bf2oe_aperture::evaluate(d,c,moving);
            CHECK(result.bounds&&result.restored&&d->EndScene()==S_OK);
            CHECK(d->GetRenderTargetData(c.bounds.rt.p,box.p)==S_OK);
            CHECK(d->GetRenderTargetData(c.checked.rt.p,rows.p)==S_OK);
            D3DLOCKED_RECT b{},r{};
            CHECK(box.p->LockRect(&b,nullptr,D3DLOCK_READONLY)==S_OK&&rows.p->LockRect(&r,nullptr,D3DLOCK_READONLY)==S_OK);
            const auto bounds=(float*)b.pBits;
            const float kind=((float*)r.pBits)[2];
            int errors=0;
            for(int y=py-43;y<=py+43;++y)for(int x=px-44;x<=px+44;++x){
                bool hit=x>=bounds[0]&&x<bounds[2]&&y>=bounds[1]&&y<bounds[3];
                if(hit){
                    int k=kind==2?x-int(bounds[0]):y,q=kind==2?y:x;
                    auto s=(float*)((BYTE*)r.pBits+r.Pitch*k);
                    hit=(q>=s[0]&&q<s[1])||(kind==3&&q>=s[2]&&q<s[3]);
                }
                const bool blocked=split&&x>=px-2&&x<px+2&&y>=py-2&&y<py+2;
                errors+=hit!=(x>=left[y]&&x<right[y]&&!blocked);
            }
            CHECK(box.p->UnlockRect()==S_OK&&rows.p->UnlockRect()==S_OK);
            if(errors)fprintf(logFile,"walking frame=%d errors=%d mode=%g\n",frame,errors,kind);
            CHECK(errors==0);
        }
        fprintf(logFile,"900p walking 48 guided + 48 depth-only frames exact\n");
    }
    const bool haveModel=sampleGlass.role==bf2oe_model::Role::Curved;
    bf2oe_model::Pass modelPass;
    for(int kind=0;kind<(haveModel?(w==1600?31:25):15);++kind){
        bf2oe_model::Observation proof{};
        modelPass.retire();
        in.modelSeed=kind>=15;
        const bool tilted=kind>=25;
        const int sx=(kind==26||kind==28)?-1:1,sy=(kind==27||kind==28)?-1:1;
        const bool hand=kind==19||kind==21||kind==22||kind==24;
        const int radius=kind>=19?h*14/100:kind>=15?h/9:kind==5?4:h/4;
        const int cx=tilted?w/2+sx*86:kind>=19?w/2-(hand?h/15:0):kind>=15?w/2+(kind==15?-2:2)*radius:kind==6?radius:w/2+(kind==2?-radius/2:kind==1?radius*2/3:0);
        const int cy=h/2+(tilted?sy*20:kind==1?radius/4:0);
        const bool circle=kind==0||kind==1||kind==9||kind==11||kind>=15;
        const bool accept=kind<=2||kind==8||kind==14||kind==9||kind==11||kind==12||kind==13||(kind>=15&&kind!=21&&kind!=22&&kind<29);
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
        int x0=cx-half,x1=cx+half+1,y0=cy-radius,y1=cy+radius+1;
        if(tilted){
            // Two separated circular stops projected obliquely. Reference
            // is their exact discrete intersection, not a fitted ellipse.
            wall.clear();x0=w;x1=0;y0=h;y1=0;
            for(int y=0;y<h;++y){
                left[y]=right[y]=0;
                for(int x=0;x<w;++x){
                    const int u=sx*(x-w/2),v=sy*(y-h/2);
                    if((u-128)*(u-128)+(v-42)*(v-42)>139*139||
                       (u-57)*(u-57)+(v-4)*(v-4)>123*123)continue;
                    if(!left[y])left[y]=x;
                    right[y]=x+1;
                }
                if(!right[y]){wall.push_back({0,y,w,y+1});continue;}
                x0=(std::min)(x0,left[y]);x1=(std::max)(x1,right[y]);
                y0=(std::min)(y0,y);y1=y+1;
                wall.push_back({0,y,left[y],y+1});wall.push_back({right[y],y,w,y+1});
            }
        }
        if(kind!=4)CHECK(d->Clear(DWORD(wall.size()),wall.data(),D3DCLEAR_ZBUFFER,0,kind==13?.99995f:.3f,0)==S_OK);
        if(kind==29){
            D3DRECT leak{right[cy+7],cy+7,w,cy+8};
            CHECK(d->Clear(1,&leak,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        }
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
            if(kind==8&&x>=blocker.x1&&x<blocker.x2&&y>=blocker.y1&&y<blocker.y2)return false;
            if(kind==14&&std::abs(x-cx)<=1&&std::abs(y-cy)<=1)return false;
            return (!hand||y<arm.y1||x<arm.x1||x>=arm.x2)&&
                   (kind!=24||y<extra.y1||x<extra.x1||x>=extra.x2);
        };
        if(kind==21){
            D3DRECT breach{cx-1,cy-radius-6,cx+2,cy-radius+1};
            CHECK(d->Clear(1,&breach,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        }
        D3DRECT mark{cx+radius/3,cy-3,cx+radius/3+4,cy+4};
        CHECK(d->Clear(1,&mark,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
        in.x=kind==6?cx:w/2;in.y=h/2;in.maxPercent=kind==30?20:kind==10||kind==22?25:80;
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
                if(tilted){proof.pixel.x=w/2+sx*148;proof.pixel.y=h/2+sy*53;}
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
        if(kind==0||kind==7||kind==8||kind==13||kind==14){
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
            if(kind==8||kind==14)CHECK(!strcmp(trial.scanDirection,"connected"));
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
        if(w==1600&&(kind==8||kind==9||kind==4)){
            auto pure=in;pure.locate=true;
            measure(d,kind==4?"depth_empty":kind==8?"depth_graph":"depth_fast",
                [&](){return bf2oe_aperture::evaluate(d,c,pure).bounds!=nullptr;});
            if(kind!=4){
                auto trusted=in;trusted.modelSeed=true;
                measure(d,kind==8?"connected":"trusted_fast",[&](){return bf2oe_aperture::evaluate(d,c,trusted).bounds!=nullptr;});
            }
            result=bf2oe_aperture::evaluate(d,c,in);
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
            live_mask_bounds::PaneSet choices{3,{2,1},result.rows,result.bounds};
            RECT huge{220,360,1280,540};
            measure(d,"joint_resolve",[&](){return live_mask_bounds::evaluate(d,reduction,src.texture.p,w,h,2,80,
                false,resolved.target.p,false,&choices).eligible;});
            for(int test=0;test<8;++test){
                CHECK(d->ColorFill(src.target.p,nullptr,0)==S_OK);
                if(test>=6){
                    // Equal-size windows equidistant from screen center.
                    // Projected optical alignment must outrank material order.
                    RECT left{680,400,780,500},right{820,400,920,500};
                    choices.eligible=3;
                    choices.confidence[0]=test==6?.95f:.67f;
                    choices.confidence[1]=test==6?.67f:.95f;
                    CHECK(d->ColorFill(src.target.p,&left,0x00ff0000)==S_OK);
                    CHECK(d->ColorFill(src.target.p,&right,0x0000ff00)==S_OK);
                }
                if(test<2){
                    CHECK(d->ColorFill(src.target.p,&pane,test?0x0000ff00:0x00ff0000)==S_OK);
                    CHECK(d->ColorFill(src.target.p,&second,test?0x00ff0000:0x0000ff00)==S_OK);
                }
                if(test==3)CHECK(d->ColorFill(src.target.p,&huge,0x00ff0000)==S_OK);
                if(test==4){
                    choices.eligible=2;
                    CHECK(d->ColorFill(src.target.p,&pane,0x00ff0000)==S_OK);
                }
                const auto out=live_mask_bounds::evaluate(d,reduction,src.texture.p,w,h,2,test==5?10:80,false,resolved.target.p,false,&choices);
                CHECK(out.eligible&&out.restored);
                bf2oe_model::Summary sample;
                bf2oe_scene::LensEvidence stats{};
                CHECK(sample.issue(d,resolved.texture.p,out.texture,reduction.winners[reduction.previous].texture.p,false,w,h,720,2,stats));
                for(int k=0;sample.serial&&k<1000;++k){
                    sample.event.p->GetData(nullptr,0,D3DGETDATA_FLUSH);
                    sample.poll(&stats);if(sample.serial)Sleep(1);
                }
                fprintf(logFile,"900p joint GPU %d %s channel=%u pixels=%u\n",test,stats.summary,stats.channel,stats.pixels);
                CHECK(stats.valid);
                if(test>=6)CHECK(stats.channel==UINT(test-5)&&stats.pixels==10000);
                else if(test<2)CHECK(stats.channel==UINT(test+1)&&stats.pixels==48000);
                else if(test==3||test==5){
                    CHECK(!stats.pixels);
                    if(test==3)CHECK(!strcmp(stats.summary,"over_limit"));
                }
                else CHECK(stats.channel==5&&stats.pixels>150000);
            }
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
        if(w==320&&(kind==0||kind==8||kind==19||kind==7)){
            bf2oe_model::Summary sample;
            bf2oe_scene::LensEvidence rowStats;
            CHECK(sample.issue(d,result.rows,result.bounds,nullptr,true,w,h,192,22,rowStats));
            for(int k=0;sample.serial&&k<1000;++k){
                sample.event.p->GetData(nullptr,0,D3DGETDATA_FLUSH);
                sample.poll(&rowStats);if(sample.serial)Sleep(1);
            }
            unsigned reference=0;
            if(accept)for(int y=0;y<h;++y)for(int x=left[y];x<right[y];++x)
                reference+=uncovered(x,y);
            fprintf(logFile,"surface summary rows %d count=%u expected=%u\n",kind,rowStats.pixels,reference);
            CHECK(rowStats.valid&&rowStats.pixels==reference);
        }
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
        }else if(accept)CHECK(v[0]==x0&&v[1]==y0&&v[2]==x1&&v[3]==y1);
        else CHECK(v[0]==0&&v[1]==0&&v[2]==0&&v[3]==0);
        CHECK(box.p->UnlockRect()==S_OK);
        CHECK(d->GetRenderTargetData(c.checked.rt.p,rows.p)==S_OK);
        CHECK(rows.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        if(accept){
            const float layout=((float*)lock.pBits)[2];
            const bool columns=layout==2;
            if(kind==8||kind==14)CHECK(layout==3);
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                const int k=columns?x-x0:y;
                if(k<0||k>=h)continue;
                const auto r=(float*)((BYTE*)lock.pBits+k*lock.Pitch);
                const int pos=columns?y:x;
                const bool expected=x>=left[y]&&x<right[y]&&uncovered(x,y);
                CHECK(((pos>=r[0]&&pos<r[1])||(layout==3&&pos>=r[2]&&pos<r[3]))==expected);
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
        if(tilted)fprintf(logFile,"surface tilted %d changed=%d\n",kind,changed);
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
    if(w==1600){
        // Compare the two mask producers on this device, outside readback.
        // A full disk with a central foreground post must stay a full disk.
        constexpr DWORD fvf=D3DFVF_XYZRHW|D3DFVF_DIFFUSE;
        struct Vertex{float x,y,z,rhw;DWORD color;};
        Ref<IDirect3DVertexBuffer9> vb;Ref<IDirect3DIndexBuffer9> ib;
        CHECK(d->CreateVertexBuffer(32*sizeof(Vertex),D3DUSAGE_WRITEONLY,fvf,D3DPOOL_DEFAULT,vb.out(),nullptr)==S_OK);
        CHECK(d->CreateIndexBuffer(180,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,ib.out(),nullptr)==S_OK);
        Vertex* vertices=nullptr;WORD* indices=nullptr;
        CHECK(vb.p->Lock(0,0,(void**)&vertices,0)==S_OK&&ib.p->Lock(0,0,(void**)&indices,0)==S_OK);
        for(int k=0;k<32;++k){
            const float angle=k*.19634954f;
            vertices[k]={800+225*std::cos(angle),450+225*std::sin(angle),.2f,1,0xffffffff};
            if(k>=2){*indices++=0;*indices++=WORD(k-1);*indices++=WORD(k);}
        }
        CHECK(vb.p->Unlock()==S_OK&&ib.p->Unlock()==S_OK);
        CHECK(d->SetFVF(fvf)==S_OK&&d->SetStreamSource(0,vb.p,0,sizeof(Vertex))==S_OK&&d->SetIndices(ib.p)==S_OK);
        live_mask_capture::Context raster;
        live_mask_bounds::Context reduction;
        masked_zoom::Context warm;
        CHECK(modelPass.prepare(d,color.p,warm,&raster,&reduction)==S_OK);
        const auto full=warm.gpu.mask.p,compact=warm.gpu.spare.p;
        CHECK(full&&compact&&modelPass.eye.p);
        D3DSURFACE_DESC runs{},glass{};
        CHECK(full->GetLevelDesc(0,&glass)==S_OK&&compact->GetLevelDesc(0,&runs)==S_OK);
        auto check=[](HRESULT hr,const char*){return SUCCEEDED(hr);};
        CHECK(warm.gpu.prepare_surfaces(d,desc,runs,1,check)&&warm.gpu.mask.p==compact);
        CHECK(warm.gpu.prepare_surfaces(d,desc,glass,1,check)&&warm.gpu.mask.p==full);
        bf2oe_model::Observation proof{};
        proof.selection.anchor.role=bf2oe_model::Role::Flat;proof.selection.anchor.filled=true;
        proof.selection.flat=1;proof.pixel={800,450,575,225,1025,675,true};proof.width=w;proof.height=h;
        const auto domain=bf2oe_scene::Snapshot::read(d).bound;
        D3DRECT post{760,430,840,590};
        CHECK(d->Clear(1,&post,D3DCLEAR_ZBUFFER,0,.01f,0)==S_OK);
        CHECK(d->BeginScene()==S_OK);
        auto pane=[&](){
            modelPass.retire();
            return modelPass.surface(d,proof,{D3DPT_TRIANGLELIST,0,0,32,0,30},domain,raster,reduction,80,false,{},1,1).ready;
        };
        CHECK(pane());
        measure(d,"pane",pane);
        bf2oe_model::Summary sample;
        bf2oe_scene::LensEvidence receipt{};
        CHECK(sample.issue(d,raster.texture.p,reduction.levels.back()->texture.p,nullptr,false,w,h,720,7,receipt));
        fprintf(logFile,"900p sample %s\n",receipt.summary);
        CHECK(sample.serial==7);
        // Fixture-only drain. Production polls once without flushing.
        for(int poll=0;sample.serial&&poll<1000;++poll){
            sample.event.p->GetData(nullptr,0,D3DGETDATA_FLUSH);
            sample.poll(&receipt);
            if(sample.serial)Sleep(1);
        }
        fprintf(logFile,"900p stats %s n=%u bounds=%u,%u,%u,%u\n",receipt.summary,receipt.pixels,
            receipt.box[0],receipt.box[1],receipt.box[2],receipt.box[3]);
        CHECK(receipt.valid&&receipt.pixels>150000&&receipt.pixels<160000);
        bf2oe_scene::LensEvidence newest{};
        newest.select(1);
        CHECK(sample.issue(d,raster.texture.p,reduction.levels.back()->texture.p,nullptr,false,w,h,720,13,newest));
        CHECK(sample.serial==13);
        newest.select(3);
        CHECK(sample.issue(d,raster.texture.p,reduction.levels.back()->texture.p,nullptr,false,w,h,720,13,newest));
        for(int poll=0;sample.serial&&poll<1000;++poll){
            sample.event.p->GetData(nullptr,0,D3DGETDATA_FLUSH);
            sample.poll(&newest);
            if(sample.serial)Sleep(1);
        }
        CHECK(!sample.serial&&!newest.valid&&!newest.pixels&&newest.eligibleChannels==3&&
              !std::strcmp(newest.summary,"not_sampled"));
        Ref<IDirect3DSurface9> argb;
        CHECK(d->CreateOffscreenPlainSurface(w,h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,argb.out(),nullptr)==S_OK);
        CHECK(d->GetRenderTargetData(raster.target.p,argb.p)==S_OK);
        D3DLOCKED_RECT raw{};
        CHECK(argb.p->LockRect(&raw,nullptr,D3DLOCK_READONLY)==S_OK);
        unsigned count=0;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x)
            count+=(((DWORD*)((BYTE*)raw.pBits+y*raw.Pitch))[x]&0xff0000)!=0;
        CHECK(argb.p->UnlockRect()==S_OK&&count==receipt.pixels);
        CHECK(d->EndScene()==S_OK);
        CHECK(d->SetIndices(nullptr)==S_OK&&d->SetStreamSource(0,nullptr,0,0)==S_OK);
        CHECK(d->SetVertexDeclaration(nullptr)==S_OK);
        modelPass.reset();
    }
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
                        const float layout=static_cast<float*>(data.pBits)[2];
                        if(actual&&layout==2){
                            auto column=(float*)((BYTE*)data.pBits+(x-int(extent[0]))*data.Pitch);
                            actual=y>=column[0]&&y<column[1];
                        }else actual=actual&&((x>=row[0]&&x<row[1])||
                            (layout==3&&x>=row[2]&&x<row[3]));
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
    if(h==2160){
        // The former fixed 1536-pixel ceiling must not override the configured limit.
        const D3DRECT broad[]={{x-804,y-64,x+804,y-60},{x-804,y+60,x+804,y+64},
            {x-804,y-60,x-800,y+60},{x+800,y-60,x+804,y+60}};
        for(UINT limit:{80u,70u}){
            CHECK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
            CHECK(d->Clear(4,broad,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
            CHECK(d->BeginScene()==S_OK);
            auto wide=in;wide.modelSeed=true;wide.maxPercent=limit;
            auto graph=bf2oe_aperture::evaluate(d,pass.geometry,wide);
            CHECK(graph.restored&&graph.bounds&&d->EndScene()==S_OK);
            CHECK(d->GetRenderTargetData(pass.geometry.bounds.rt.p,readBound.p)==S_OK);
            D3DLOCKED_RECT data{};CHECK(readBound.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
            auto b=static_cast<const float*>(data.pBits);
            fprintf(logFile,"wide cap=%u width=%g\n",limit,b[2]-b[0]);
            CHECK(b[2]-b[0]==(limit==80?1600:0));
            CHECK(readBound.p->UnlockRect()==S_OK);
        }
    }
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
#ifdef BF2OE_EDGE_SUITE
extern "C" int test_optical_edge(IDirect3D9*,HWND);
#endif
extern "C" void __stdcall Run(HWND,HINSTANCE,char*,int){
    logFile=fopen("report.txt","w");setvbuf(logFile,nullptr,_IONBF,0);
    if(models()||tubes())return;
    auto window=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,320,240,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    auto dll=LoadLibraryW(GetFileAttributesW(L"backend.dll")==INVALID_FILE_ATTRIBUTES?L"d3d9.dll":L".\\backend.dll");
    auto create=(IDirect3D9*(WINAPI*)(UINT))GetProcAddress(dll,"Direct3DCreate9");
    Ref<IDirect3D9> api;api.p=create?create(D3D_SDK_VERSION):nullptr;
    if(!api.p||!window){fprintf(logFile,"no device factory\n");return;}
#ifdef BF2OE_EDGE_SUITE
    const int edge=test_optical_edge(api.p,window);
    fprintf(logFile,"surface edge result=%d\n",edge);
    if(edge)return;
#endif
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
