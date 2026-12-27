#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <vector>
#include "model_optic.hpp"

extern "C" void __stdcall Run(void*,void*,char*,int){
    using namespace bf2oe_model;
    auto* file=fopen("corpus.bin","rb");
    auto* out=fopen("results.txt","w");
    if(!file||!out)return;
    unsigned counts[2];
    while(fread(counts,sizeof counts,1,file)==1){
        Borrowed mesh{};mesh.stride=48;mesh.vcount=counts[0];mesh.icount=3*counts[1];
        if(mesh.vcount>vertexLimit||counts[1]>faceLimit)break;
        std::vector<Byte> vb(48*mesh.vcount),ib(2*mesh.icount);
        if(fread(vb.data(),1,vb.size(),file)!=vb.size()||fread(ib.data(),1,ib.size(),file)!=ib.size())break;
        mesh.vb=vb.data();mesh.ib=ib.data();
        const auto a=classify(mesh,{0,0,mesh.vcount,counts[1],1},0);
        fprintf(out,"%d\n",int(a.filled||a.rectangular||a.role==Role::Curved));
    }
    fclose(out);fclose(file);
}
