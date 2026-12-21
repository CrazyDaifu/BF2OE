#pragma once
#include "model_optic.hpp"
#include <string>
static bf2oe_model::Anchor sampleGlass,sampleRing;
static int models(){
    using namespace bf2oe_model;
    if(GetFileAttributesW(L"models.bin")==INVALID_FILE_ATTRIBUTES)return 0;
    FILE* f=fopen("models.bin","rb");CHECK(f);
    U header[6],positives=0,controls=0,flat=0;
    while(fread(header,sizeof header,1,f)==1){
        U expected=header[0],lod=header[1],n=header[2],count=header[3];
        CHECK(n<=MaxSegments&&lod<MaxLods&&count<=n&&header[5]<256);
        std::string name(header[5],' ');CHECK(fread(name.data(),1,name.size(),f)==name.size());
        Borrowed b{};b.stride=48;b.count=lod+1;b.lod[lod].n=n;
        std::vector<Byte> vertices,indices;
        for(U j=0;j<count;++j){
            U desc[4];CHECK(fread(desc,sizeof desc,1,f)==1&&desc[0]<n);
            U nv=desc[2],nf=desc[3];CHECK(nv<=100000&&nf<=200000);
            b.lod[lod].segments[desc[0]]={b.vcount,b.icount,nv,nf,desc[1]};
            vertices.resize((nv+b.vcount)*48);
            indices.resize((nf*3+b.icount)*2);
            CHECK(fread(vertices.data()+48*b.vcount,48,nv,f)==nv);
            CHECK(fread(indices.data()+2*b.icount,6,nf,f)==nf);
            b.vcount+=nv;b.icount+=nf*3;
        }
        b.vb=vertices.data();b.ib=indices.data();
        auto s=select(b,lod);
        fprintf(logFile,"model %s lod=%u expected=%u role=%u slot=%u paired=%d\n",
            name.c_str(),lod,expected,U(s.anchor.role),s.anchor.slot,s.anchor.paired);
        if(expected==3){
            CHECK(s.unique()&&s.anchor.role==Role::Curved&&s.anchor.slot==header[4]&&s.anchor.paired);
            ++positives;
            if(name=="bf4_ak12_pkas"){
                sampleGlass=s.anchor;
                const auto& raw=b.lod[lod].segments[s.anchor.slot];
                auto* geometry=fopen("glass.bin","wb");CHECK(geometry);
                CHECK(fwrite(b.vb+48*raw.first,48,raw.n,geometry)==raw.n);
                CHECK(fwrite(b.ib+2*raw.index,6,raw.faces,geometry)==raw.faces);
                fclose(geometry);
                auto& original=b.lod[lod];
                auto glass=original.segments[s.anchor.slot];
                original.segments[s.anchor.slot]={};
                auto open=select(b,lod);
                CHECK(open.anchor.role==Role::Ring&&open.rings==1&&!open.curved);
                sampleRing=open.anchor;
                original.segments[s.anchor.slot]=glass;
            }
            const uintptr_t mesh=0x12300;
            const unsigned revision=100+positives;
            Selection current;
            CHECK(catalog.put(mesh,revision,lod,s));
            CHECK(catalog.get(mesh,revision,lod,current)&&current.anchor.slot==header[4]);
            CHECK(!catalog.get(mesh,revision+1,lod,current)&&!current.unique());
            CHECK(!catalog.get(mesh,revision,lod+1,current));
            CHECK(!catalog.put(mesh,revision-1,lod,s));
            auto& seg=b.lod[lod].segments[header[4]];
            auto& layer=b.lod[lod];CHECK(layer.n<MaxSegments);
            layer.segments[layer.n++]=seg;
            CHECK(!select(b,lod).unique());--layer.n;
            auto saved=indices;
            indices[2*seg.index]=indices[2*seg.index+1]=255;
            CHECK(classify(b,seg,0).role==Role::None);
            indices=saved;b.ib=indices.data();
            vertices[seg.first*48+24]=15;
            CHECK(classify(b,seg,0).role==Role::None);
        }
        if(expected==1){CHECK(s.anchor.role==Role::Flat&&!s.anchor.paired);++flat;}
        if(!expected){CHECK(s.anchor.role!=Role::Curved);++controls;}
    }
    CHECK(feof(f)&&positives==7&&flat==1&&controls>=7&&sampleGlass.role==Role::Curved);
    fclose(f);fprintf(logFile,"assets glass=%u flat=%u negativeLODs=%u\n",positives,flat,controls);
    return 0;
}
