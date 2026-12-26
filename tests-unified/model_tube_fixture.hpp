#pragma once
#include "model_optic_cache.hpp"
static bf2oe_model::Anchor sampleTube;
static int tubes(){
    using namespace bf2oe_model;
    if(GetFileAttributesW(L"opaque.bin")==INVALID_FILE_ATTRIBUTES)return 0;
    FILE* f=fopen("opaque.bin","rb");CHECK(f);
    U header[4],total=0,selected=0,controls=0,reticle=0;
    LARGE_INTEGER freq{};QueryPerformanceFrequency(&freq);
    long long ticks=0;
    while(fread(header,sizeof header,1,f)==1){
        const U lod=header[0],count=header[1];
        CHECK(lod<MaxLods&&count<=128&&header[3]<256);
        std::string name(header[3],' ');CHECK(fread(name.data(),1,name.size(),f)==name.size());
        Borrowed b{};b.stride=48;b.count=lod+1;b.lod[lod].n=count;
        std::vector<Byte> vb,ib;
        for(U j=0;j<count;++j){
            U desc[3];CHECK(fread(desc,sizeof desc,1,f)==1);
            const U nv=desc[0],nf=desc[1];CHECK(nv<=100000&&nf<=100000);
            b.lod[lod].segments[j]={b.vcount,b.icount,nv,nf,desc[2]};
            vb.resize((nv+b.vcount)*48);ib.resize((3*nf+b.icount)*2);
            if(nv)CHECK(fread(vb.data()+48*b.vcount,48,nv,f)==nv);
            if(nf)CHECK(fread(ib.data()+2*b.icount,6,nf,f)==nf);
            b.vcount+=nv;b.icount+=3*nf;
        }
        b.vb=vb.data();b.ib=ib.data();
        LARGE_INTEGER start{},end{};QueryPerformanceCounter(&start);
        const auto result=tube::for_lod(b,lod,header[2]!=2,true);
        QueryPerformanceCounter(&end);ticks+=end.QuadPart-start.QuadPart;
        ++total;
        if(header[2]==2){
            CHECK(result.unique()&&result.anchor.role==Role::Tube&&result.flat==1);
            CHECK(result.overlay.role==Role::Flat&&result.overlay.slot!=result.anchor.slot);
            CHECK(result.overlay.vertices==25&&result.overlay.faces==32);
            CHECK(b.lod[lod].segments[result.anchor.slot].alpha==0);
            CHECK(tube::for_lod(b,lod,false,false).anchor.role==Role::Flat);
            ++reticle;
        }
        if(result.unique()){
            const auto& a=result.anchor;
            fprintf(logFile,"tube %s lod=%u stripped=%u slot=%u center=%g,%g,%g r=%g\n",
                name.c_str(),lod,header[2],a.slot,a.x,a.y,a.z,a.rx);
            CHECK(a.role==Role::Tube&&a.paired);
            ++selected;
            if(name=="gbrif_l86a2"&&lod==1&&!header[2]){
                sampleTube=a;
                auto& s=b.lod[lod].segments[a.slot];
                FILE* target=fopen("tube.bin","wb");CHECK(target);
                CHECK(fwrite(vb.data()+48*s.first,48,a.vertices,target)==a.vertices);
                CHECK(fwrite(ib.data()+2*s.index,6,a.faces,target)==a.faces);
                fclose(target);
            }
        }
        if(name.find("iron")!=std::string::npos||name=="kni_knife"||name=="usrif_m24"||
           name=="bf4_m16a4"||name=="bf4_ak12"){
            ++controls;CHECK(!result.unique());
        }
    }
    CHECK(feof(f)&&sampleTube.role==Role::Tube&&controls>=6&&reticle==1);
    fclose(f);
    fprintf(logFile,"opaque LODs=%u candidates=%u negatives=%u cpu_ms=%.2f\n",
            total,selected,controls,1000.*ticks/freq.QuadPart);
    return 0;
}
