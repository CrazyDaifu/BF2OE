#pragma once
#include "profile.hpp"
namespace SmokeOcclusion {
struct Key { Id effect, instance, play; }; // template token, instance ID, playback generation
inline bool same(Key a,Key b) {
    return a.effect==b.effect && a.instance==b.instance && a.play==b.play;
}
struct Proxy { Id id,address,meshTemplate; };
enum Observation { Unknown, Gone, Owned, Pending, Invalid };
enum Creation { Failed, Created, RejectOwned, CursorConflictOwned, Uncertain };
struct Binding { Id effect,mesh; Profile profile; };
enum Phase { Waiting, Live, Retiring, Finished };
struct Cloud {
    Key key;
    Id binding,start;
    Vec center;
    Phase phase;
    bool cancelled;
    Proxy proxy;
};
inline bool nearby(Vec a,Vec b,Id range) {
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z,r=float(range);
    return x*x+y*y+z*z<=r*r;
}

// Single simulation owner. No game writes in callbacks. Clock is simulation ms,
// modulo 2^32. A clock reset requires a fresh world token, even for the same map.
template<Id MaxTypes=64,Id MaxClouds=32>
class Controller {
    Settings cfg;
    Binding cache[MaxTypes];
    Cloud clouds[MaxClouds];
    Id types=0,count=0,world=0;
    bool busy=false,closing=false,fault=false;
    Id attempts=0;
    bool accepting(Id mapToken) const {
        return world && mapToken==world && !busy && !closing && !fault && cfg.enabled;
    }
    bool expired(const Cloud& c,Id age) const {
        return c.cancelled || closing || fault || age>=cfg.delayMs+cache[c.binding].profile.activeMs;
    }
    template<class Engine>
    void step(Engine& engine,Cloud& c,Id now,const Vec* player) {
        const Binding& b=cache[c.binding];
        const Id age=now-c.start;
        if(c.phase==Finished) return;
        if(expired(c,age)) c.cancelled=true;
        const bool want=!c.cancelled && age>=cfg.delayMs && player &&
                        valid(*player) && nearby(*player,c.center,cfg.radius);
        if(!want && !c.cancelled && age>=cfg.delayMs && player && valid(*player))
            attempts|=0x200;
        if(c.phase==Retiring) {
            // Do not repeat a submitted request, including an ambiguous return.
            if(engine.observe(c.proxy)!=Gone) return;
            attempts|=0x100;
            c.phase=Waiting;
        }
        if(c.phase==Live) {
            // Nothing to read from the ID tree until a transition is due.
            if(want) return;
            Observation state=engine.observe(c.proxy);
            if(state==Unknown) return;
            if(state==Gone) { c.phase=Waiting; c.cancelled=true; }
            else if(state==Pending) { c.phase=Retiring; c.cancelled=true; return; }
            else if(state==Invalid) { fault=true; return; }
            else {
                c.phase=Retiring;
                engine.retire(c.proxy);
                return;
            }
        }
        if(c.phase!=Waiting) return;
        if(c.cancelled) { c.phase=Finished; return; }
        if(!want) return;
        const Creation result=engine.create(b.mesh,c.center,c.proxy);
        attempts|=1u<<Id(result);
        if(result==Created) c.phase=Live;
        else if(result==RejectOwned || result==CursorConflictOwned) {
            if(result==CursorConflictOwned) fault=true;
            c.phase=Live;
            c.cancelled=true;
            if(engine.observe(c.proxy)==Owned) {
                c.phase=Retiring;
                engine.retire(c.proxy);
            }
        }
        else {
            c.phase=Finished;
            if(result==Uncertain) fault=true; // Never duplicate an unclaimed creation.
        }
    }
public:
    bool begin(Id mapToken,Settings s) {
        if(!mapToken || world || busy || !s.enabled || !s.radius || s.radius>10000 ||
           !s.minAxisMm || s.minAxisMm>200000 || !s.minMs || s.minMs>30000 ||
           s.delayMs>120000 || s.leadMs>120000 || !s.maxMs || s.maxMs>600000) return false;
        world=mapToken; cfg=s; types=count=attempts=0; closing=fault=false;
        return true;
    }
    // Provide the host's vetted global whitelist. Source resolves only current-world
    // EffectBundles and already registered private mesh templates. No name borrowing.
    template<class Source>
    bool bind(Id mapToken,Id token,const char* name,const char* const* names,Id n,Source& source) {
        if(!accepting(mapToken) || !token || !names) return false;
        Id i=0;
        while(i<n && !equalName(name,names[i])) ++i;
        if(i==n) return false;
        for(i=0;i<types;++i) if(cache[i].effect==token) return true;
        if(types==MaxTypes) return false;
        Profile profile;
        if(!source.extract(token,cfg,profile)) return false;
        const Id mesh=source.resolve(profile.size);
        if(!mesh) return false;
        cache[types++]={token,mesh,profile};
        return true;
    }
    // Center offset transformed with the emitter's world axes. Mesh itself stays upright.
    bool start(Id mapToken,Key key,Id now,Vec origin,const Vec* axes=nullptr) {
        if(!accepting(mapToken) || !key.instance || !key.play || !valid(origin)) return false;
        for(Id i=0;i<count;++i) if(same(clouds[i].key,key)) return false;
        Id slot=count;
        if(count==MaxClouds) {
            slot=0;
            while(slot<count && clouds[slot].phase!=Finished)++slot;
            if(slot==count)return false;
        }
        Id i=0;
        while(i<types && cache[i].effect!=key.effect) ++i;
        if(i==types) return false;
        Vec d=cache[i].profile.offset;
        if(axes) {
            const Vec &x=axes[0],&y=axes[1],&z=axes[2];
            d={x.x*d.x+y.x*d.y+z.x*d.z,x.y*d.x+y.y*d.y+z.y*d.z,x.z*d.x+y.z*d.y+z.z*d.z};
        }
        if(cache[i].profile.vertical!=AutoOffset)d.y=float(cache[i].profile.vertical)/1000.f;
        const Vec center={origin.x+d.x,origin.y+d.y,origin.z+d.z};
        if(!valid(center)) return false;
        clouds[slot]={key,i,now,center,Waiting,false,{}};
        if(slot==count)++count;
        return true;
    }
    // Only when the cloud is actually cleared. Root TTL alone is not a stop signal.
    void clear(Id mapToken,Key key) {
        if(mapToken!=world || busy) return;
        for(Id i=0;i<count;++i) if(same(clouds[i].key,key)) clouds[i].cancelled=true;
    }
    template<class Engine>
    bool update(Id mapToken,Id now,const Vec* player,Engine& engine,bool shutdown=false) {
        if(!world || mapToken!=world || busy || !engine.ready(mapToken)) return false;
        busy=true;
        closing=closing || shutdown;
        for(Id i=0;i<count;) {
            if(!engine.ready(mapToken)) {busy=false;return false;}
            Cloud& c=clouds[i];
            step(engine,c,now,player);
            // Keep a tombstone until natural expiry to suppress duplicate events.
            if(c.phase==Finished && (closing || now-c.start>=cache[c.binding].profile.ms))
                c=clouds[--count];
            else ++i;
        }
        busy=false;
        return !fault && (!closing || !count);
    }
    // Called only after engine teardown, never as a substitute for live shutdown.
    bool invalidate(Id mapToken) {
        if(busy || mapToken!=world) return false;
        count=types=world=0;
        return true;
    }
    Id tracked() const {return count;}
    bool needsPosition(Id now) const {
        // Keep processing outstanding retirements and deduplication records even
        // on steps where no cloud is eligible for a distance check.
        for(Id i=0;i<count;++i) {
            const Cloud& c=clouds[i];
            Id age=now-c.start;
            if(c.phase!=Finished && age>=cfg.delayMs && !expired(c,age))return true;
        }
        return false;
    }
    Id results() const {return attempts;}
    Id primaryFor(Id token) const {
        for(Id i=0;i<types;++i) if(cache[i].effect==token) return cache[i].profile.primary;
        return 0;
    }
    // A reused emitter can start a new cloud while its old particles persist.
    void detach(Id mapToken,Key key) {
        if(mapToken!=world || busy) return;
        for(Id i=0;i<count;++i) if(same(clouds[i].key,key)) clouds[i].key.play=0;
    }
    bool uncertain() const {return fault;}
};
} // namespace SmokeOcclusion
