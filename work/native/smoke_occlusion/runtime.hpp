#pragma once
#include "engine.hpp"

namespace SmokeOcclusion {
struct Runtime {
    Api api;
    Config config;
    Controller<maxNames,32> control;
    Id generation,now,accepted,skipped;
    double fraction;
    bool running;
    struct Late {
        Key key;
        Id at,index,n,particles[64];
        Matrix matrix;
    } late[32];
    Id waiting,seen;

    void initialize(Id e) {
        // (5,2) invalidates the previous world. Never dereference its objects.
        if(generation)control.invalidate(generation);
        generation=e;now=accepted=skipped=waiting=seen=api.notices=0;fraction=0;running=false;
        api.note(1,"--- simulation world started ---\r\n");
        Settings settings;
        if(!api.open(e,config,settings)||!control.begin(e,settings)){
            api.note(4,"startup: manager, renderer or settings unavailable\r\n");
            return;
        }
        World<Api> source={api,e,settings.minAxisMm,{},{},{}};
        for(Id i=0;i<gridCount;++i)api.registered[i]=0;
        accepted=source.prepare(control,config);
        running=true;
        api.note(8,control.primaryFor(api.find("e_hgr_SmokeGrenade"))?
            "hand: bound at startup\r\n":"hand: not bound at startup\r\n");
    }
    void schedule(Id e,Key key,Id at,const Matrix& m) {
        Vec axes[3]={{m.m[0],m.m[1],m.m[2]},{m.m[4],m.m[5],m.m[6]},{m.m[8],m.m[9],m.m[10]}};
        if(control.start(e,key,at,pos(m),axes))seen|=1;
    }
    // The bundle may be gone by the following simulation step. Copy only
    // numeric identity, the transform and template IDs of systems actually present.
    void defer(Id object,Key key,const Matrix& matrix,Id index) {
        if(waiting>=32)return;
        for(Id i=0;i<waiting;++i)if(same(late[i].key,key))return;
        Id first,last;
        if(!api.read(object+0x174,first)||!api.read(object+0x178,last)||!first||
           last<=first||last-first>256||(last-first)%4){seen|=2;return;}
        Late& item=late[waiting];
        item.key=key;item.matrix=matrix;item.at=now;item.index=index;item.n=0;
        for(Id p=first;p<last;p+=4) {
            Id instance=api.word(p);
            if(instance && api.word(instance)==api.renderer+0x21fe48){
                Id token=api.word(instance+0x2c);
                if(token)item.particles[item.n++]=token;
            }
        }
        if(item.n)++waiting;else seen|=2;
    }
    void resolve(Id e) {
        World<Api> source={api,e,config.axis,{},{},{}};
        Templates<World<Api>> src={source,api.renderer};
        for(Id i=0;i<waiting && api.owner(e);++i) {
            const Late& item=late[i];
            const char* name=config.names[item.index];
            if(api.find(name)!=item.key.effect ||
               !control.bind(e,item.key.effect,name,&name,1,src)){
                api.note(16,"effect: late binding rejected\r\n");continue;
            }
            const Id primary=control.primaryFor(item.key.effect);
            Id j=0;
            while(j<item.n && item.particles[j]!=primary)++j;
            if(j==item.n){seen|=2;continue;}
            api.note(32,"effect: late binding succeeded\r\n");
            schedule(e,item.key,item.at,item.matrix);
        }
        waiting=0;
    }
    void tick(Id e,float dt) {
        if(!e || !(dt>0 && dt<=1.f))return;
        if(generation!=e)initialize(e);
        if(!running || !api.owner(e))return;
        fraction+=double(dt)*1000.;
        int amount=int(fraction);fraction-=amount;now+=Id(amount);
        if(waiting)resolve(e);
        if(skipped)api.note(64,"effect: owner mismatch\r\n");
        if(seen&2)api.note(128,"effect: primary system absent\r\n");
        if(seen&1)api.note(256,"effect: accepted\r\n");
        if(!control.tracked()||!api.owner(e))return;
        Vec player;
        Objects<Api> engine={api,e};
        bool located=api.player(player);
        if(!located)api.note(512,"player: no valid position\r\n");
        control.update(e,now,located?&player:nullptr,engine);
        Id results=control.results();
        if(results&(1u<<Created))api.note(1024,"proxy: created\r\n");
        if(results&~(1u<<Created))api.note(2048,"proxy: creation failed or unconfirmed\r\n");
    }
    void effect(Id e,Id instance,bool start) {
        if(!running || generation!=e || !instance)return;
        const Id effect=*(Id*)(instance+0x14);
        const Id primary=control.primaryFor(effect);
        if(!api.owner(e)){
            if(primary && start)++skipped;
            return;
        }
        Id index=0;
        if(!primary) {
            char name[129];
            if(!start || !effect || !api.stringAt(effect+12,name,sizeof name))return;
            while(index<config.count && !equalName(config.names[index],name))++index;
            if(index==config.count || !eligibleName(name))return;
        }
        Key key;
        if(!identify(api,instance,1,key) || key.effect!=effect)return;
        if(!start){control.detach(e,key);return;}
        if(primary && !hasPrimary(api,instance,primary)){seen|=2;return;}
        // The getter can update a dirty transform. Do not invoke it on an AI worker.
        using MatrixOf=Id(__thiscall*)(Id);
        Matrix m;
        if(api.word(0x8ff488+0x80)!=0x71db50 ||
           !api.read(((MatrixOf)0x71db50)(instance),m))return;
        if(primary)schedule(e,key,now,m);
        else defer(instance,key,m,index);
    }
};
static Runtime session;
static volatile long gate=0;
extern "C" long __cdecl _InterlockedExchange(long volatile*,long);
#pragma intrinsic(_InterlockedExchange)
static void notice(Id instance,bool start) {
    if(!ready || _InterlockedCompareExchange(&gate,1,0))return;
    if(ready) session.effect(Id(generation),instance,start);
    _InterlockedExchange(&gate,0);
}
using Method=void(__thiscall*)(Id);
extern "C" __declspec(dllexport) void __fastcall FogLoading(Id cm,Id) {
    _InterlockedExchange(&ready,0);
    _InterlockedExchange(&generation,generation==2147483647?1:generation+1);
    ((Method)0x6fb5f0)(cm);
}
extern "C" __declspec(dllexport) void __fastcall FogLoaded(Id cm,Id) {
    long e=generation;
    ((Method)0x6fe230)(cm);
    if(e && e==generation)_InterlockedExchange(&ready,1);
}
extern "C" __declspec(dllexport) void __fastcall FogStarted(Id object,Id) {
    ((Method)0x641be0)(object);
    notice(object,true);
}
extern "C" __declspec(dllexport) void __fastcall FogStopped(Id object,Id) {
    notice(object,false);
    ((Method)0x642bc0)(object);
}
extern "C" __declspec(dllexport) unsigned char __fastcall FogStep(Id server,Id,float dt) {
    if(ready && !_InterlockedCompareExchange(&gate,1,0)) {
        if(ready)session.tick(Id(generation),dt);
        _InterlockedExchange(&gate,0);
    }
    return ((unsigned char(__thiscall*)(Id,float))0x4c8380)(server,dt);
}
} // namespace SmokeOcclusion
