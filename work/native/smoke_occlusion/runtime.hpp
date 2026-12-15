#pragma once
#include "engine.hpp"

namespace SmokeOcclusion {
struct Runtime {
    Api api;
    Config config;
    Workspace workspace;
    Controller<maxNames,32> control;
    Id generation,now,accepted,skipped;
    double fraction;
    bool running;
    Id observedPermit;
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
        observedPermit=SmokeVfs::mountedGeneration;
        if(!api.open(e,config,settings)||!control.begin(e,settings)){
            api.note(4,"startup: unavailable, see preceding status\r\n");
            return;
        }
        World<Api> source={api,e,settings.minAxisMm,workspace};
        for(Id i=0;i<gridCount;++i)api.registered[i]=0;
        accepted=source.prepare(control,config);
        api.flush();
        running=true;
        Path summary;summary.used=0;summary.append("templates: ");Api::appendInt(summary,accepted);
        summary.append("/");Api::appendInt(summary,config.count);summary.append(" accepted, max ms ");
        Api::appendInt(summary,settings.maxMs);summary.append("\r\n");api.note(0,summary.text);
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
        Id slot=0;
        while(slot<waiting && !same(late[slot].key,key))++slot;
        Id first,last;
        if(config.rules[index].options.x && config.rules[index].options.life) {
            if(slot<waiting)return;
            Late& item=late[waiting++];
            item.key=key;item.matrix=matrix;item.at=now;item.index=index;item.n=1;
            item.particles[0]=ExplicitEffect;
            return;
        }
        if(!api.read(object+0x174,first)||!api.read(object+0x178,last)||!first||
           last<=first||last-first>256||(last-first)%4){seen|=2;return;}
        Late& item=late[slot];
        if(slot==waiting) {
            item.key=key;item.matrix=matrix;item.at=now;item.index=index;item.n=0;
        }
        for(Id p=first;p<last && item.n<64;p+=4) {
            Id instance=api.word(p);
            if(instance && api.word(instance)==api.renderer+0x21fe48){
                Id token=api.word(instance+0x2c);
                Id j=0;while(j<item.n && item.particles[j]!=token)++j;
                if(token && j==item.n)item.particles[item.n++]=token;
            }
        }
        if(!item.n)seen|=2;
        else if(slot==waiting)++waiting;
    }
    void resolve(Id e) {
        World<Api> source={api,e,config.axis,workspace};

        for(Id i=0;i<waiting && api.owner(e);++i) {
            const Late& item=late[i];
            const char* name=config.rules[item.index].name;
            if(api.find(name)!=item.key.effect ||
               !source.bind(control,item.key.effect,config.rules[item.index])){
                api.note(16,"effect: late binding rejected\r\n");continue;
            }
            const Id primary=control.primaryFor(item.key.effect);
            Id j=0;
            while(primary!=ExplicitEffect && j<item.n && item.particles[j]!=primary)++j;
            if(j==item.n){seen|=2;continue;}
            api.note(32,"effect: late binding succeeded\r\n");
            schedule(e,item.key,item.at,item.matrix);
        }
        waiting=0;
        api.flush();
    }
    void tick(Id e,float dt) {
        if(!e || !(dt>0 && dt<=1.f))return;
        if(generation!=e || (!running && SmokeVfs::mounted && observedPermit!=SmokeVfs::mountedGeneration))initialize(e);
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
        bool needed=control.needsPosition(now);
        bool located=needed && api.player(player);
        if(needed && !located)api.note(512,"player: no valid position\r\n");
        control.update(e,now,located?&player:nullptr,engine);
        Id results=control.results();
        if(results&(1u<<Created))api.note(1024,"proxy: created\r\n");
        if(results&0x100)api.note(0x10000000,"proxy: left object registry\r\n");
        if(results&0x200)api.note(0x20000000,"effect: outside configured radius\r\n");
        if(results&~(0x300u|(1u<<Created)))api.note(2048,"proxy: creation failed or unconfirmed\r\n");
    }
    void inspect(Id e,Id instance,Id emitter,bool start) {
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
            while(index<config.count && !equalName(config.rules[index].name,name))++index;
            if(index==config.count || !eligibleName(name))return;
        }
        Key key;
        if(!identify(api,instance,1,key) || key.effect!=effect)return;
        if(!start){control.detach(e,key);return;}
        if(primary && primary!=ExplicitEffect && !hasPrimary(api,emitter,primary)){seen|=2;return;}
        // The getter can update a dirty transform. Do not invoke it on an AI worker.
        using MatrixOf=Id(__thiscall*)(Id);
        Matrix m;
        if(api.word(0x8ff488+0x80)!=0x71db50 ||
           !api.read(((MatrixOf)0x71db50)(instance),m))return;
        if(primary)schedule(e,key,now,m);
        else defer(emitter,key,m,index);
    }
    // Parent bundles start before children. The child's callback supplies live
    // particle proof while the parent supplies the whitelist identity and pose.
    void effect(Id e,Id instance,bool start) {
        if(!running || e!=generation || !instance)return;
        inspect(e,instance,instance,start);
        if(!start || !api.owner(e))return;
        Id parent=api.word(instance+0x28);
        for(Id i=1;parent && i<6 && api.word(parent)==api.base+0x4ff488;++i) {
            inspect(e,parent,instance,true);
            parent=api.word(parent+0x28);
        }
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
