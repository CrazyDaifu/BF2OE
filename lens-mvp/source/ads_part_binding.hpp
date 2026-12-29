#pragma once
#include "sight_probe_core.hpp"

// Detect a part which is cut out of the fixed full-model body on an
// alternate LOD. Geometry alone never authorizes a pose write.
namespace bf2oe_part_binding {
using namespace bf2oe_sight;
struct Point { float p[3]; };
struct Bounds {
    Point lo,hi;
    U n;
    void add(Point v){
        if(!n)lo=hi=v;
        for(U i=0;i<3;i++){
            if(v.p[i]<lo.p[i])lo.p[i]=v.p[i];
            if(v.p[i]>hi.p[i])hi.p[i]=v.p[i];
        }
        ++n;
    }
    bool separate(const Bounds& b)const{
        for(U i=0;i<3;i++)if(hi.p[i]+.015f<b.lo.p[i]||b.hi.p[i]+.015f<lo.p[i])return true;
        return false;
    }
};
template<class Visit> static bool walk(const Borrowed& src,U lod,Visit visit){
    const auto& l=src.lod[lod];
    if(!l.n||l.n>MaxSegments)return false;
    U left=32768;
    for(U i=0;i<l.n;i++){
        const auto& s=l.segments[i];
        if(!s.faces||!s.n)continue;
        if(s.n>left||s.first>src.vcount||s.n>src.vcount-s.first)return false;
        left-=s.n;
        auto v=src.vb+48*s.first;
        for(U j=0;j<s.n;j++,v+=48){
            const U part=v[24];
            if(part>=MaxParts)return false;
            Point p;std::memcpy(&p,v,12);
            for(float x:p.p)if(!(std::fabs(x)<10000))return false;
            visit(part,p);
        }
    }
    return true;
}
static U split(const Borrowed& src,U lod){
    if(!src.vb||src.stride!=48||!lod||lod>=src.count||src.count>MaxLods||
       src.vcount>2000000||src.lod[lod].n<2||src.lod[0].n<2)return 0;
    Bounds hip[MaxParts]={},aim[MaxParts]={};
    if(!walk(src,lod,[&](U k,Point p){aim[k].add(p);}))return 0;
    U candidates=0;
    for(U k=1;k<MaxParts;k++)if(aim[k].n>=24)candidates|=1u<<k;
    if(!candidates||!aim[0].n||!walk(src,0,[&](U k,Point p){hip[k].add(p);}))return 0;
    U mask=0,probes=0;
    for(U k=1;k<MaxParts;k++){
        if(!(candidates&(1u<<k))||hip[k].n<3||!aim[k].separate(hip[k])||aim[k].separate(hip[0]))continue;
        // Bounded cold check, never sample a GPU buffer on aim entry.
        if(++probes>2)return 0;
        Point sample[8];U count=0,index=0;
        if(!walk(src,lod,[&](U i,Point p){
            if(i==k&&count<8&&index++==count*(aim[k].n-1)/7)sample[count++]=p;
        })||count!=8)return 0;
        U matches=0;
        if(!walk(src,0,[&](U i,Point p){
            if(i||matches==255)return;
            for(U j=0;j<8;j++)if(!(matches&(1u<<j))){
                float d=0;
                for(U axis=0;axis<3;axis++){float v=p.p[axis]-sample[j].p[axis];d+=v*v;}
                if(d<=.002f*.002f)matches|=1u<<j;
            }
        }))return 0;
        if(matches==255)mask|=1u<<k;
    }
    return mask;
}
}
