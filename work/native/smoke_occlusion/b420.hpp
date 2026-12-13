#pragma once
#include "controller.hpp"
namespace SmokeOcclusion {
// Call only on the effect owner, after the original start branch was accepted.
// Copy identity now. A cached source may already be recycled at the next step.
template<class Reader>
bool identify(Reader& mem,Id instance,Id play,Key& key) {
    Id vt,token,id;
    unsigned char dead,pending;
    if(!instance || !play || !mem.read(instance,vt) || vt!=mem.base+0x4ff488 ||
       !mem.read(instance+0x10,id) || !id || !mem.read(instance+0x14,token) || !token ||
       !mem.read(instance+0x13d,dead) || dead ||
       !mem.read(instance+0x142,pending) || pending) return false;
    key={token,id,play};
    return true;
}
// One validated SpriteParticleSystem template per layer. The owner resolves the
// child list, type, world and local transform. No command execution or renderer writes.
template<class Reader>
bool type0(Reader& mem,Id renderer,Id sprite,Vec position,bool named,Layer& layer) {
    Id t=0,vt=0;
    if(!renderer || !sprite || !mem.read(sprite+0x9c,t) || !t ||
       !mem.read(t,vt) || vt!=renderer+0x21f300) return false;
    unsigned char loop=0;
    Layer l;
    if(!mem.read(t+0x1d4,l.emit) || !mem.read(t+0x1d8,l.delay) ||
       !mem.read(t+0x84,l.ttl) || !mem.read(t+0x80,l.variation) ||
       !mem.read(t+0x10,l.frequency) || !mem.read(t+0x148,l.size) ||
       !mem.read(t+0x18,l.radius) || !mem.read(t+0x6c,loop) || loop>1) return false;
    l.position=position; l.namedSmoke=named; l.looping=loop!=0;l.particleTemplate=t;
    layer=l;
    return true;
}
// X592 permits partially populated particle lists. A sound, a short burst
// or a failed factory must not stand in for the persistent smoke layer.
template<class Reader>
bool hasPrimary(Reader& mem,Id instance,Id primary) {
    Id first,last;
    if(!primary || !mem.read(instance+0x174,first) || !mem.read(instance+0x178,last) ||
       !first || first>=last || last-first>64*4 || (last-first)%4)return false;
    for(Id p=first;p<last;p+=4) {
        Id system,vt,source;
        if(mem.read(p,system) && system && mem.read(system,vt) &&
           vt==mem.renderer+0x21fe48 && mem.read(system+0x2c,source) && source==primary)
            return true;
    }
    return false;
}
struct Child { Id sprite; Vec position; bool named; };
// Only standard, axis-aligned child emitters in this prototype. The provider
// excludes sound and rejects unsupported, rotated or incomplete child lists.
template<class Provider>
struct Templates {
    Provider& data;
    Id renderer;
    // Keep the 64-layer scratch array out of the caller's stack frame.
#ifdef _MSC_VER
    __declspec(noinline)
#endif
    bool extract(Id token,const Settings& cfg,Profile& out) {
        Id count=0; bool stock=false;
        if(!data.describe(token,count,stock) || !count || count>64) return false;
        Layer layers[64];
        for(Id i=0;i<count;++i) {
            Child ch;
            if(!data.child(token,i,ch) ||
               !type0(data,renderer,ch.sprite,ch.position,ch.named,layers[i])) return false;
        }
        return estimate(layers,count,cfg,stock,out);
    }
    Id resolve(Vec size) { return data.mesh(size); }
};

// Never constructed by startup. Bindings must prove B420 image and thread,
// current world, manager identity, private mesh registration and col0-only LOD.
// Memory reads and registry lookup distinguish missing from unreadable.
template<class Bindings>
struct Objects {
    Bindings& api;
    Id world;
    bool ready(Id mapToken) {return mapToken==world && api.owner(mapToken);}
    bool cursors(Id& object,Id& type) {
        return api.read(api.manager+0x20,object) && api.read(api.templates+0x54,type);
    }
    bool restore(Id previous,Id oldType,Id created,Id mesh) {
        Id selected,type;
        if(!cursors(selected,type) || (selected!=previous && selected!=created) ||
           (type!=oldType && type!=mesh) || !api.validSelection(previous,oldType)) return false;
        api.restoreChecked(previous,oldType);
        return cursors(selected,type) && selected==previous && type==oldType;
    }
    Observation observe(const Proxy& proxy) {
        Id object=0;
        if(!ready(world) || !api.lookup(proxy.id,object)) return Unknown;
        if(!object || object!=proxy.address) return Gone;
        Id vt,id,type,flags,parent;
        unsigned char dead,pending;
        if(!api.read(object,vt) || !api.read(object+0x10,id) ||
           !api.read(object+0x14,type) || !api.read(object+4,flags) ||
           !api.read(object+0x28,parent) || !api.read(object+0x13d,dead) ||
           !api.read(object+0x142,pending)) return Unknown;
        if(id!=proxy.id || type!=proxy.meshTemplate || vt!=api.base+0x4fc4c0)
            return Invalid;
        if(dead || pending) return Pending;
        if(parent || (flags&0x20) || !(flags&0x200)) return Invalid;
        return Owned;
    }
    Creation create(Id mesh,Vec position,Proxy& out) {
        Id objectCursor,templateCursor;
        if(!ready(world) || !api.privateMesh(mesh) ||
           !cursors(objectCursor,templateCursor)) return Failed;
        const Vec rotation={0,0,0};
        Id object=api.spawn(mesh,&position,&rotation);
        if(!ready(world)) return Uncertain;
        // A null result can still change the object cursor. Never restore a
        // stale cursor or clobber an unrelated selection made inside init.
        const bool restored=restore(objectCursor,templateCursor,object,mesh);
        if(!object) return restored?Failed:Uncertain;
        if(!ready(world)) return Uncertain;
        Id id=0;
        if(!api.read(object+0x10,id) || !id) return Uncertain;
        out={id,object,mesh};
        if(observe(out)!=Owned) return Uncertain;
        if(!restored) return CursorConflictOwned;
        Id flags,component,vt;
        Vec actual;
        if(!api.read(object+4,flags) || !(flags&0x100) ||
           !api.read(object+0x40,component) || !component ||
           !api.read(component,vt) || vt!=api.base+0x5174d8 ||
           !api.read(object+0xb8,actual) || !valid(actual) ||
           actual.x!=position.x || actual.y!=position.y || actual.z!=position.z)
            return RejectOwned;
        return Created;
    }
    void retire(const Proxy& proxy) {
        // Caller just revalidated the ID tree, marked the request submitted
        // and is still on the same owner. Do not touch the object after this.
        api.submit(proxy.address);
    }
};
#if defined(_MSC_VER) && defined(_M_IX86)
// Typed B420 operations for a validated binding. No detours, static initializers
// or callable product entry points. X079/X081/X083/X452, preferred base 0x400000.
struct Calls {
    Id base,manager,templates;
    Id spawn(Id mesh,const Vec* point,const Vec* rotation) const {
        using Create=Id(__thiscall*)(Id,Id,const Vec*,const Vec*);
        return ((Create)(base+0x331350))(base+0x60f838,mesh,point,rotation);
    }
    bool lookup(Id id,Id& result) const {
        using Find=Id(__thiscall*)(Id,Id);
        result=((Find)(base+0x3231e0))(manager,id);
        return true;
    }
    void restoreChecked(Id object,Id type) const {
        using Select=void(__thiscall*)(Id,Id);
        ((Select)(base+0x2d8770))(manager,object);
        ((Select)(base+0x1c9490))(templates,type);
    }
    void submit(Id object) const {
        using Retire=unsigned char(__stdcall*)(Id);
        ((Retire)(base+0x409e0))(object);
    }
};
#endif
} // namespace SmokeOcclusion
