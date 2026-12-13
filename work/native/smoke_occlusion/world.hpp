#pragma once
#include "b420.hpp"
#include "catalog.hpp"

namespace SmokeOcclusion {
constexpr Id maxNames=265;
struct Config {
    Id magic,radius,delay,lead,minMs,axis,count;
    char names[maxNames][129];
    bool decode(Id bytes,Settings& s) const {
        if(magic!=0x31474f46 || !count || count>maxNames || bytes!=28+129*count) return false;
        for(Id i=0;i<count;++i) {
            const char* n=names[i];
            if(!n[0] || n[128]) return false;
            for(Id j=0;n[j];++j) {
                char c=n[j];
                if(!(c>='A'&&c<='Z') && !(c>='a'&&c<='z') && !(c>='0'&&c<='9') &&
                   c!='_' && !(j && (c=='.'||c=='-'))) return false;
            }
        }
        s.enabled=true;s.radius=radius;s.delayMs=delay;s.leadMs=lead;s.minMs=minMs;s.minAxisMm=axis;
        return true;
    }
};
inline bool includes(const char* a,const char* needle) {
    for(;*a;++a) {
        Id i=0;
        while(needle[i]) {
            char c=a[i];
            if(c>='A'&&c<='Z') c+=32;
            if(c!=needle[i]) break;
            ++i;
        }
        if(!needle[i]) return true;
    }
    return false;
}
inline Id chooseGrid(Vec size,Id minAxis) {
    Id best=gridCount;
    float score=1e9f;
    for(Id i=0;i<gridCount;++i) {
        Vec g=grids[i].size;
        if(!fits(g,minAxis)) continue;
        // Allow at most 2% extra coverage per axis, avoid tiny substitutes.
        float x=g.x/size.x,y=g.y/size.y,z=g.z/size.z;
        if(!(x>=.6f && y>=.6f && z>=.6f && x<=1.02f && y<=1.02f && z<=1.02f)) continue;
        float d=(x-1)*(x-1)+(y-1)*(y-1)+(z-1)*(z-1);
        if(d<score){score=d;best=i;}
    }
    return best;
}
inline bool eligibleName(const char* name) {
    return !includes(name,"wheel") && !includes(name,"tracksmoke") &&
           !includes(name,"track_smoke");
}
struct Matrix {float m[16];};
inline Vec pos(const Matrix& a){return {a.m[12],a.m[13],a.m[14]};}
inline bool nearValue(float a,float b){return a>=b-.0001f && a<=b+.0001f;}

// X592/X604. ObjectTemplateManager owns the names and records. Resolve in
// one owner callback, then keep only numeric profile values and the map token.
template<class Api>
struct World {
    Api& api;
    Id mapToken,minAxis;
    Id models[gridCount];
    bool tried[gridCount];
    Child children[64];
    bool describe(Id effect,Id& n,bool& calibrated) {
        Id begin,end,vt;
        calibrated=false;n=0;
        if(!api.read(effect,vt)||vt!=api.base+0x4ff850 ||
           !api.read(effect+0x21c,begin)||!api.read(effect+0x220,end)||
           !begin || end<=begin || end-begin>256 || (end-begin)%4) return false;
        for(Id j=begin;j<end;j+=4) {
            Id r,type,ptr;
            char name[129];
            if(!api.read(j,r)||!r||!api.stringAt(r+4,name,sizeof name))return false;
            ptr=api.find(name);
            if(!ptr || !api.read(ptr,type)) return false;
            if(type!=api.base+0x501aa0) {
                if((name[0]=='S'||name[0]=='s') && name[1]=='_') continue;
                return false;
            }
            Matrix m;
            if(!api.read(r+0x28,m)||!valid(pos(m)))return false;
            for(Id row=0;row<3;++row)for(Id col=0;col<3;++col)
                if(!nearValue(m.m[row*4+col],row==col?1.f:0.f))return false;
            children[n++]={ptr,pos(m),includes(name,"smoke")};
        }
        return n!=0;
    }
    bool child(Id,Id i,Child& ch){if(i>=64)return false;ch=children[i];return true;}
    template<class T> bool read(Id addr,T& result){return api.read(addr,result);}
    Id mesh(Vec size) {
        Id i=chooseGrid(size,minAxis);
        if(i==gridCount)return 0;
        if(!tried[i]) {
            tried[i]=true;
            models[i]=api.registerGrid(mapToken,i);
        }
        return models[i];
    }
    template<class Control>
    Id prepare(Control& control,const Config& cfg) {
        Id accepted=0;
        Templates<World> src={*this,api.renderer};
        for(Id i=0;i<cfg.count && api.owner(mapToken);++i) {
            const char* name=cfg.names[i];
            if(!eligibleName(name))continue;
            const Id token=api.find(name);
            if(token && control.bind(mapToken,token,name,&name,1,src)) ++accepted;
        }
        return accepted;
    }
};
} // namespace SmokeOcclusion
