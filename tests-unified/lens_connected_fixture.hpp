#pragma once

// Test only. Ask the device for the final mask, never for its connectivity
// labels. The CPU oracle works solely from the rectangles sent to Clear.
static int connected_fixture(IDirect3DDevice9* d,int w,int h){
    if(w!=320||h!=240)return 0;
    Ref<IDirect3DSurface9> color,depth,box,runs,pixels;
    CHECK(d->GetRenderTarget(0,color.out())==S_OK&&d->GetDepthStencilSurface(depth.out())==S_OK);
    D3DSURFACE_DESC desc{};
    CHECK(color.p->GetDesc(&desc)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,box.out(),nullptr)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(1,h,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,runs.out(),nullptr)==S_OK);
    CHECK(d->CreateOffscreenPlainSurface(w,h,desc.Format,D3DPOOL_SYSTEMMEM,pixels.out(),nullptr)==S_OK);
    bf2oe_aperture::Context ctx;
    bf2oe_reticle_clip::Context hud;
    live_mask_capture::Context hint;
    CHECK(live_mask_capture::prepare(d,hint,desc)==S_OK);
    masked_zoom::Context zoom;
    const D3DVIEWPORT9 vp{0,0,UINT(w),UINT(h),0,1};
    CHECK(d->SetViewport(&vp)==S_OK);
    CHECK(d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE)==S_OK);
    // The opening is deliberately offset from both the viewport center and
    // a four-pixel grid. Every positive case splits both a row and a column.
    struct Scenario {const char* name; unsigned shape; UINT cap; bool leak;};
    const Scenario cases[]={
        {"small-island",0,80,false},{"medium-island",1,80,false},
        {"island-leak",1,80,true},{"cross-notches",2,80,false},
        {"notch-leak",2,80,true},{"at-limit",1,50,false},
        {"over-limit",1,49,false},{"restored",0,80,false},
        {"support-empty",3,80,false},{"support-present",4,80,false},
        {"axis-at-edge",5,80,false},{"narrow-slot",6,80,false},{"sparse",7,80,false}
    };
    for(int variant=0;variant<2;++variant)for(const auto& test:cases){
        const bool pure=variant!=0;
        if((pure&&(test.shape==3||test.shape==4))||(!pure&&test.shape>=5))continue;
        std::vector<D3DRECT> walls{{93,73,221,77},{93,167,221,171},
                                   {93,77,97,167},{217,77,221,167}};
        if(test.shape==0||(test.shape>=3&&test.shape<=6))walls.push_back({174,111,177,115});
        if(test.shape==6){
            walls.push_back({97,77,217,103});
            walls.push_back({97,139,217,167});
        }
        if(test.shape==7)walls.push_back({99,79,151,165});
        if(test.shape==1)walls.push_back({171,93,196,111});
        if(test.shape==2){
            walls.push_back({176,77,189,106});
            walls.push_back({97,133,137,145});
        }
        const D3DRECT slit{217,128,221,129};
        CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff101010,1,0)==S_OK);
        CHECK(d->Clear(DWORD(walls.size()),walls.data(),D3DCLEAR_ZBUFFER,0,.25f,0)==S_OK);
        if(test.leak)CHECK(d->Clear(1,&slit,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);

        std::vector<BYTE> open(w*h,1),member(w*h,0);
        auto paint=[&](const D3DRECT& r,BYTE value){
            for(int y=r.y1;y<r.y2;++y)for(int x=r.x1;x<r.x2;++x)open[y*w+x]=value;
        };
        for(const auto& wall:walls)paint(wall,0);
        if(test.leak)paint(slit,1);
        const int seed=(h/2)*w+w/2;
        CHECK(open[seed]);
        std::vector<int> queue{seed};
        member[seed]=1;
        int l=w,r=0,t=h,b=0;
        bool exterior=false;
        for(size_t i=0;i<queue.size();++i){
            const int p=queue[i],x=p%w,y=p/w;
            l=(std::min)(l,x);r=(std::max)(r,x+1);t=(std::min)(t,y);b=(std::max)(b,y+1);
            if(!x||x==w-1||!y||y==h-1){exterior=true;break;}
            for(int q:{p-1,p+1,p-w,p+w})if(open[q]&&!member[q]){
                member[q]=1;queue.push_back(q);
            }
        }
        CHECK(exterior==test.leak);
        if(!exterior&&test.shape!=6)CHECK(l==97&&r==217&&t==77&&b==167);
        const bool accept=test.shape<5&&test.shape!=3&&!exterior&&UINT((std::max)(r-l,b-t))*100u<=test.cap*UINT((std::min)(w,h));
        bf2oe_aperture::Input in{color.p,depth.p,vp,UINT(w/2),UINT(h/2),test.cap,true};
        if(pure){in.modelSeed=false;in.locate=true;}
        if(test.shape==5)in.x=100;
        if(test.shape==3||test.shape==4){
            in.support=hint.texture.p;in.modelSeed=false;in.locate=true;
            CHECK(d->ColorFill(hint.target.p,nullptr,test.shape==3?0u:0x00ff0000u)==S_OK);
        }
        CHECK(d->BeginScene()==S_OK);
        auto result=bf2oe_aperture::evaluate(d,ctx,in);
        CHECK(result.hr==S_OK&&result.restored&&result.rows&&result.bounds);
        if(accept){
            // Inject a uniform thermal input. Verify that only actual runs
            // can change color, including those on the far side of an island.
            CHECK(d->ColorFill(hint.target.p,nullptr,0xffff0000)==S_OK);
            masked_zoom::Settings settings{};
            settings.centerX=w*.5f;settings.centerY=h*.5f;settings.ratio=1;
            settings.liveBounds=result.bounds;settings.seedRows=true;
            settings.thermal=true;settings.heat=hint.texture.p;
            settings.maximumExtentPercent=test.cap;
            auto paint=masked_zoom::render_gpu_data(d,zoom,result.rows,w,h,{0,0,UINT(w),UINT(h)},
                {color.p,depth.p,vp,true},settings,0,masked_zoom::FailPoint::none,nullptr);
            CHECK(paint.drawn&&paint.restored);
            CHECK(d->GetRenderTargetData(color.p,pixels.p)==S_OK);
            D3DLOCKED_RECT map{};CHECK(pixels.p->LockRect(&map,nullptr,D3DLOCK_READONLY)==S_OK);
            unsigned count=0;
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                auto line=(DWORD*)((BYTE*)map.pBits+map.Pitch*y);
                if((line[x]&0xffffff)!=0x101010){CHECK(member[y*w+x]);++count;}
            }
            CHECK(count>queue.size()/2&&pixels.p->UnlockRect()==S_OK);
            CHECK(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff101010,1,0)==S_OK);
        }
        CHECK(hud.publish(d,{},1,w,h,vp,test.cap,{},result.rows,result.bounds,true,{}));
        bool submitted=false;
        CHECK(hud.draw(d,[&](){return d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff00ff00,1,0);},&submitted)==S_OK&&submitted);
        CHECK(d->EndScene()==S_OK);

        D3DLOCKED_RECT lock{};
        CHECK(d->GetRenderTargetData(ctx.bounds.rt.p,box.p)==S_OK);
        CHECK(box.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        const auto* bounds=static_cast<const float*>(lock.pBits);
        bool exact=accept?(bounds[0]==l&&bounds[1]==t&&bounds[2]==r&&bounds[3]==b):
                          (!bounds[0]&&!bounds[1]&&!bounds[2]&&!bounds[3]);
        fprintf(logFile,"connected %s box=%g,%g,%g,%g reference=%u\n",test.name,
                bounds[0],bounds[1],bounds[2],bounds[3],accept?unsigned(queue.size()):0u);
        CHECK(box.p->UnlockRect()==S_OK);
        if(!exact)for(auto plane:{&ctx.linked,&ctx.checked}){
            CHECK(d->GetRenderTargetData(plane->rt.p,runs.p)==S_OK);
            CHECK(runs.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
            for(int y:{76,77,111,120,166,167}){
                auto a=(float*)((BYTE*)lock.pBits+y*lock.Pitch);
                fprintf(logFile,"connected %d %d %g %g %g %g\n",plane==&ctx.checked,y,a[0],a[1],a[2],a[3]);
            }
            runs.p->UnlockRect();
        }
        CHECK(exact);
        if(accept){
            CHECK(d->GetRenderTargetData(ctx.checked.rt.p,runs.p)==S_OK);
            CHECK(runs.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
            const float mode=static_cast<const float*>(lock.pBits)[2];
            unsigned missed=0,extra=0;
            for(int y=0;y<h;++y){
                const auto* row=reinterpret_cast<const float*>(static_cast<const BYTE*>(lock.pBits)+y*lock.Pitch);
                for(int x=0;x<w;++x){
                    const bool hit=x>=l&&x<r&&y>=t&&y<b&&
                        ((x>=row[0]&&x<row[1])||(x>=row[2]&&x<row[3]));
                    missed+=!hit&&member[y*w+x];extra+=hit&&!member[y*w+x];
                }
            }
            CHECK(runs.p->UnlockRect()==S_OK);
            fprintf(logFile,"connected %s mode=%g missed=%u extra=%u\n",test.name,mode,missed,extra);
            CHECK(mode==3&&missed==0&&extra==0);
        }
        // The original HUD must pass through on empty/rejected bounds.
        CHECK(d->GetRenderTargetData(color.p,pixels.p)==S_OK);
        CHECK(pixels.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
        unsigned mismatch=0;
        for(int y=0;y<h;++y){
            const auto* line=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(lock.pBits)+y*lock.Pitch);
            for(int x=0;x<w;++x)mismatch+=(line[x]&0xffffffu)!=
                (!accept||member[y*w+x]?0x00ff00u:0x101010u);
        }
        CHECK(pixels.p->UnlockRect()==S_OK);
        fprintf(logFile,"connected %s HUD mismatch=%u\n",test.name,mismatch);
        CHECK(mismatch==0);
    }
    return 0;
}
