#pragma once
#include "b420.hpp"
#include "catalog.hpp"

namespace SmokeOcclusion {
constexpr Id maxNames=265, maxBytes=262144;
struct Rule {Options options;char name[132];};
static_assert(sizeof(Rule)==152,"FOG2 layout");
inline Id number(const unsigned char* data) {
    return Id(data[0]) | Id(data[1])<<8 | Id(data[2])<<16 | Id(data[3])<<24;
}
inline bool legal(const char* name) {
    if(!name[0])return false;
    for(Id i=0;i<=128;++i) {
        const char c=name[i];
        if(!c)return true;
        if(!(c>='A'&&c<='Z') && !(c>='a'&&c<='z') && !(c>='0'&&c<='9') &&
           c!='_' && !(i && (c=='.'||c=='-')))return false;
    }
    return false;
}
struct Config {
    Id count,axis;
    Rule rules[maxNames];
    bool decode(const unsigned char* raw,Id bytes,const char* mod,Settings& s) {
        if(bytes<28 || bytes>maxBytes)return false;
        const bool old=number(raw)==0x31474f46;
        if(!old && number(raw)!=0x32474f46)return false;
        count=number(raw+24);
        if(!count||count>maxNames)return false;
        const Id start=old?28:32,stride=old?129:152;
        Id at=start+count*stride;
        if(old ? at!=bytes : at+4>bytes)return false;
        s.enabled=true;s.radius=number(raw+4);s.delayMs=number(raw+8);
        s.leadMs=number(raw+12);s.minMs=number(raw+16);axis=s.minAxisMm=number(raw+20);
        s.maxMs=old?Settings{}.maxMs:number(raw+28);
        for(Id i=0;i<count;++i) {
            const unsigned char* p=raw+start+i*stride;
            Rule& r=rules[i];
            if(old)r.options={0,0,0,0,AutoOffset};
            else {
                r.options={number(p),number(p+4),number(p+8),number(p+12),int(number(p+16))};
                if(!r.options.valid())return false;
                p+=20;
            }
            for(Id j=0;j<=128;++j)r.name[j]=char(p[j]);
            if(!legal(r.name))return false;
        }
        if(old)return true;
        const Id limit=bytes-4;
        Id hash=2166136261u;
        for(Id i=0;i<limit;++i)hash=(hash^raw[i])*16777619u;
        if(hash!=number(raw+limit))return false;
        bool aliased[maxNames]={};
        while(at<limit) {
            if(limit-at<8)return false;
            Id index=number(raw+at);at+=4;
            if(index>=count)return false;
            const char* scope=(const char*)(raw+at);
            while(at<limit && raw[at])++at;
            if(at==limit || !*scope)return false;
            const Id begin=++at;
            while(at<limit && raw[at])++at;
            if(at==limit || at-begin>128)return false;
            const char* effect=(const char*)(raw+begin);
            if(!legal(effect))return false;
            if(equalName(scope,mod)){
                if(aliased[index])return false;
                aliased[index]=true;
                Rule& r=rules[index];
                for(Id j=0;j<=at-begin;++j)r.name[j]=effect[j];
            }
            ++at;
        }
        // Resolve duplicate aliases before registration. A direct user override wins
        // independently of declaration order; otherwise keep the first explicit alias.
        Id unique=0;
        for(Id i=0;i<count;++i) {
            Id j=0;
            while(j<unique&&!equalName(rules[j].name,rules[i].name))++j;
            if(j==unique) {
                if(i!=j)rules[j]=rules[i];
                aliased[j]=aliased[i];++unique;
            } else if(rules[i].options.manual() && (!rules[j].options.manual() ||
                      (aliased[j] && !aliased[i]))) {
                rules[j].options=rules[i].options;aliased[j]=aliased[i];
            }
        }
        count=unique;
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
    if(!fits(size,minAxis))return gridCount;
    Id best=gridCount;
    float score=1e9f;
    for(Id i=0;i<gridCount;++i) {
        Vec g=grids[i].size;
        if(!fits(g,minAxis)) continue;
        // Use a smaller central grid if necessary. Allow at most 2% excess per axis.
        float x=g.x/size.x,y=g.y/size.y,z=g.z/size.z;
        if(x>1.02f || y>1.02f || z>1.02f)continue;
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
inline Vec direction(const Matrix& m,Vec v) {
    return {m.m[0]*v.x+m.m[4]*v.y+m.m[8]*v.z,m.m[1]*v.x+m.m[5]*v.y+m.m[9]*v.z,
            m.m[2]*v.x+m.m[6]*v.y+m.m[10]*v.z};
}
inline Matrix compose(const Matrix& parent,const Matrix& child){
    Matrix out={};
    for(Id i=0;i<16;i+=4) {
        Vec v=direction(parent,{child.m[i],child.m[i+1],child.m[i+2]});
        out.m[i]=v.x;out.m[i+1]=v.y;out.m[i+2]=v.z;
    }
    for(Id j=12;j<15;++j)out.m[j]+=parent.m[j];
    return out;
}
inline float rootSum(float a,float b,float c) {
    float x=a*a+b*b+c*c;
#if defined(_MSC_VER) && defined(_M_IX86)
    __asm { movss xmm0,x }
    __asm { sqrtss xmm0,xmm0 }
    __asm { movss x,xmm0 }
    return x;
#else
    return __builtin_sqrtf(x);
#endif
}
inline Vec project(const Matrix& m,Vec r) {
    return {rootSum(m.m[0]*r.x,m.m[4]*r.y,m.m[8]*r.z),
            rootSum(m.m[1]*r.x,m.m[5]*r.y,m.m[9]*r.z),
            rootSum(m.m[2]*r.x,m.m[6]*r.y,m.m[10]*r.z)};
}
struct Workspace { Layer layers[64];Id chain[6]; };
template<class Api>
struct World {
    Api& api;
    Id mapToken,minAxis;
    Workspace& work;
    Id models[gridCount];
    bool tried[gridCount];
    Id used,visited;
    Options opt;
    Reject reason;
    Profile profile;
    bool visit(Id effect,const Matrix& parent,Id depth) {
        if(depth>=6)return false;
        for(Id i=0;i<depth;++i)if(work.chain[i]==effect)return false;
        work.chain[depth]=effect;
        Id first,last;
        if(!api.read(effect+0x21c,first)||!api.read(effect+0x220,last)||
           !first||last<=first||last-first>256||(last-first)%4)return false;
        for(Id j=first;j<last;j+=4) {
            Id r,vt;
            char name[129];
            if(++visited>128 || !api.read(j,r)||!r||!api.stringAt(r+4,name,sizeof name))return false;
            if((name[0]=='S'||name[0]=='s') && name[1]=='_')continue;
            bool smoke=includes(name,"smoke");
            Id ptr=api.find(name);
            if(!ptr || !api.read(ptr,vt)) {if(smoke)return false;continue;}
            if(vt!=api.base+0x501aa0 && vt!=api.base+0x4ff850) {
                if(smoke)return false;
                continue;
            }
            Matrix local;
            if(!api.read(r+0x28,local))return false;
            Matrix world=compose(parent,local);
            if(!valid(pos(world)))return false;
            if(vt==api.base+0x4ff850){
                if(!visit(ptr,world,depth+1))return false;
                continue;
            }
            if(used>=64)return false;
            Layer& l=work.layers[used];
            if(!type0(api,api.renderer,ptr,pos(world),smoke,l)){
                if(smoke)return false;
                continue;
            }
            if(!valid(l.radius)||l.radius.x<0||l.radius.y<0||l.radius.z<0)return false;
            l.radius=project(world,l.radius);
            ++used;
        }
        return true;
    }
    bool extract(Id token,const Settings& cfg,Profile& out) {
        reason=InvalidLayer;
        Id vt;
        if(!api.read(token,vt)||vt!=api.base+0x4ff850)return false;
        used=visited=0;
        if(!opt.x || !opt.life) {
            if(!api.renderer){reason=NoRenderer;return false;}
            const Matrix identity={{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}};
            if(!visit(token,identity,0))return false;
        }
        reason=estimate(work.layers,used,cfg,opt,out);
        if(reason!=Ok)return false;
        profile=out;
        return true;
    }
    Id resolve(Vec size) {
        Id i=chooseGrid(size,minAxis);
        if(i==gridCount){reason=NoGrid;return 0;}
        if(!tried[i]) {
            tried[i]=true;
            models[i]=api.registerGrid(mapToken,i);
        }
        if(!models[i])reason=BadGrid;
        return models[i];
    }
    template<class Control>
    bool bind(Control& control,Id token,const Rule& rule) {
        opt=rule.options;
        const char* name=rule.name;
        if(!token || !eligibleName(name))return false;
        if(control.primaryFor(token))return true;
        reason=InvalidLayer;
        bool ok=control.bind(mapToken,token,name,&name,1,*this);
        api.report(name,reason,ok?&profile:nullptr);
        return ok;
    }
    template<class Control>
    Id prepare(Control& control,const Config& cfg) {
        Id accepted=0;
        for(Id i=0;i<cfg.count && api.owner(mapToken);++i) {
            const Rule& rule=cfg.rules[i];
            const Id token=api.find(rule.name);
            if(!token)api.report(rule.name,NoLayer,nullptr);
            else if(bind(control,token,rule))++accepted;
        }
        return accepted;
    }
};
} // namespace SmokeOcclusion
