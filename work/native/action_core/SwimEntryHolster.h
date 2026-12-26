#pragma once

#include "../../../lens-mvp/source/swim_entry_holster_render.hpp"

namespace SwimRuntime {static bool enabled();}

namespace SwimEntryHolster {
constexpr u32 ActMs=190;
constexpr u32 PoseLifetimeMs=150;
constexpr u32 FirstGearBone=54;
constexpr u32 GearBones=16;
constexpr u32 MaxBorrowedBones=FirstGearBone-1+GearBones;

struct Owner {
    void *actor,*item,*mesh,*view,*skeleton,*locals,*definitions,*response,*terrain;
    u32 actorId,itemId,epoch,thread;
};

struct State {
    Owner owner;
    PoseMatrix relativeRoot;
    u32 sampledAt,beganAt,pending,readyAt,serial,partCount;
    bool playing,ready,preStowed;
};

static State state{};
static PoseMatrix held[MaxBorrowedBones],lowered[MaxBorrowedBones],worldParts[GearBones];
static volatile u32 meshVtable;

static void clear(){state={};}

static void* selected(void* actor){
    const u32 slot=field<u32>(actor,0x1e0);
    if(slot==0xffffffffu)return nullptr;
    void* items=(u8*)actor+0x158;
    if(field<void*>(items,0)!=engine<void*>(0x8e7f50))return nullptr;
    typedef void* (__thiscall* GetItem)(void*,u32);
    return method<GetItem>(items,0x14)(items,slot);
}

using QueryItem=void* (__thiscall*)(void*,u32);
static bool heldFirearm(void* item){
    if(!item||!field<void*>(item,0))return false;
    const auto query=method<QueryItem>(item,0xc);
    return query&&query(item,*engine<u32*>(0x91c3dc))==(u8*)item+0x170&&
        field<u8>(item,0x1cc)&&!(field<u8>(item,4)&1u);
}

static void* sceneTerrain(){return *engine<void**>(0xa07e28);}

static bool wet(void* actor,void* response){
    return response&&field<u8>(response,0xfb)&&
        (field<u8>(actor,0x2d4)||field<u32>(actor,0x230)==3);
}

static u32 parts(void* mesh,void* item){
    if(!meshVtable||!mesh||field<u32>(mesh,0)!=meshVtable||field<void*>(mesh,0x2ac)!=item||
       field<u32>(mesh,0x28c)!=0)return 0;
    const float fov=field<float>(mesh,0x268);
    void* definition=field<void*>(mesh,0x258);
    if(!(fov>.1f&&fov<2.5f)||!definition||!field<u8>(definition,0x4c)||
       !field<void*>(mesh,0x25c))return 0;
    const u32 count=field<u32>(definition,0x120);
    return count<=GearBones?count:0;
}

static bool ownerCurrent(const Owner& o){
    if(!SwimRuntime::enabled()||!o.actor||o.thread!=__readfsdword(0x24))return false;
    const auto& frame=ActionCoreFrame;
    const u32 revision=frame.revision;
    if((revision&1u)||frame.facts.actor!=(u32)o.actor||frame.facts.actorEpoch!=o.epoch||
       frame.facts.inputBlocked||o.actor!=local_actor()||!LocalInfantryAccess::aliveAndControlled(o.actor)||
       field<u32>(o.actor,0x10)!=o.actorId||field<void*>(o.actor,0x28)||field<void*>(o.actor,0x1f4)||
       field<u32>(o.actor,0x2b8)||field<void*>(o.actor,0x288)!=o.skeleton||
       field<void*>(o.actor,0x48)!=o.response||sceneTerrain()!=o.terrain||
       field<void*>(o.skeleton,4)!=o.locals||field<void*>(o.skeleton,8)!=o.definitions||
       !SemanticRig::fixedAllowed(o.actor,o.skeleton))return false;
    void* view=VaultPresentation::firstPersonView(LocalInfantryAccess::currentLocalPlayer(),o.actor);
    return view==o.view&&selected(o.actor)==o.item&&field<u32>(o.item,0x10)==o.itemId&&
        frame.revision==revision;
}

static bool active(void* actor){
    const auto& o=state.owner;
    if(!state.playing||actor!=o.actor)return false;
    if(!ownerCurrent(o)||!wet(actor,o.response)||clock_ms()-state.beganAt>=ActMs||
       !field<u8>(actor,0x3c4)||!(field<u8>(o.item,4)&1u)||field<u8>(o.item,0x1cc)){
        clear();
        return false;
    }
    return true;
}

static void remember(void* skeleton,void* actor,u32 caller){
    if(!SwimRuntime::enabled()||!actor||!skeleton||
       caller!=(u32)RootHierarchyReturnAddress||!DisplayPoseCanEvaluate()||
       display_scope.skeleton!=skeleton||actor!=local_actor())return;
    if(field<u8>(actor,0x2d4)||field<u32>(actor,0x230)==3)return;
    if(state.playing)clear();
    if(state.preStowed){
        const auto& o=state.owner;
        if(o.actor==actor&&clock_ms()-state.sampledAt<=PoseLifetimeMs&&ownerCurrent(o)&&
           field<u8>(actor,0x3c4)&&(field<u8>(o.item,4)&1u)&&!field<u8>(o.item,0x1cc))return;
        state.preStowed=false;
    }
    if(field<void*>(actor,0x288)!=skeleton||field<u32>(actor,0x2b8)||
       field<void*>(actor,0x28)||field<void*>(actor,0x1f4)||field<u8>(actor,0x3c4)||
       !(field<u8>(actor,4)&2u)||!LocalInfantryAccess::aliveAndControlled(actor)||
       GestureOwnsPresentation()||!GestureLocalSkeletonProfile(actor,skeleton,false,true)){
        clear();
        return;
    }
    const auto& frame=ActionCoreFrame;
    const u32 revision=frame.revision;
    void* view=VaultPresentation::firstPersonView(LocalInfantryAccess::currentLocalPlayer(),actor);
    void* response=field<void*>(actor,0x48);
    void* item=selected(actor);
    void* mesh=item?field<void*>(item,0x38):nullptr;
    void* terrain=sceneTerrain();
    u32 count=parts(mesh,item);
    if(!view||!response||field<void*>(response,0)!=engine<void*>(0x9179f8)||
       field<void*>(response,0x18)!=actor||!terrain||!item||!heldFirearm(item)||
       (revision&1u)||frame.facts.actor!=(u32)actor||frame.facts.inputBlocked){
        clear();
        return;
    }
    u8* pose=field<u8*>(skeleton,4);
    const PoseMatrix camera=field<PoseMatrix>(pose,0),root=field<PoseMatrix>(pose,72);
    if(!PoseRigid(camera)||!PoseRigid(root)||frame.revision!=revision){clear();return;}
    // Unused attachment slots may be zero/degenerate even on stock M16.
    // Borrow only the arms/root and the original mesh's part capacity.
    for(u32 i=0;i<FirstGearBone-1;++i){
        held[i]=field<PoseMatrix>(pose,(i+1)*72);
        if(!DisplayNativeLocalMatrix(held[i])){clear();return;}
    }
    for(u32 part=0;part<count;++part){
        const u32 bone=FirstGearBone+part;
        held[bone-1]=field<PoseMatrix>(pose,bone*72);
        if(!DisplayNativeLocalMatrix(held[bone-1])){count=0;break;}
    }
    state.owner={actor,item,mesh,view,skeleton,pose,field<void*>(skeleton,8),response,terrain,
        field<u32>(actor,0x10),field<u32>(item,0x10),frame.facts.actorEpoch,__readfsdword(0x24)};
    state.relativeRoot=PoseMul(root,PoseInv(camera));
    state.sampledAt=clock_ms();
    state.partCount=count;
}

static void start(){
    state.beganAt=clock_ms();
    state.playing=true;
    state.ready=false;
    state.preStowed=false;
}

static void confirmStowed(void* actor){
    const auto& o=state.owner;
    if(!state.preStowed||state.playing||o.actor!=actor||!o.item||clock_ms()-state.sampledAt>PoseLifetimeMs||
       !ownerCurrent(o)||!wet(actor,o.response)||!field<u8>(actor,0x3c4)||
       !(field<u8>(o.item,4)&1u)||field<u8>(o.item,0x1cc)||GestureOwnsPresentation())return;
    // A previous native stow reason may have already disabled this item.
    // The confirmed new swim pose can still use the last visible held pose.
    start();
}

static void __cdecl entered(void* actor,void* itemFace){
    const auto& o=state.owner;
    if(!actor||!itemFace||o.actor!=actor||state.playing)return;
    if(clock_ms()-state.sampledAt>PoseLifetimeMs||!ownerCurrent(o)||
       field<u8>(actor,0x3c4)||!heldFirearm(o.item)||GestureOwnsPresentation()){
        clear();
        return;
    }
    if(method<QueryItem>(o.item,0xc)(o.item,*engine<u32*>(0x91c194))!=itemFace){
        clear();
        return;
    }
    if(wet(actor,o.response))start();
    else state.preStowed=true;
}

static bool apply(void* skeleton,void* actor,u32 caller){
    if(!actor||!skeleton||actor!=state.owner.actor||
       caller!=(u32)RootHierarchyReturnAddress||!DisplayPoseCanEvaluate()||
       display_scope.skeleton!=skeleton||!active(actor))return false;
    if(state.owner.skeleton!=skeleton||GestureOwnsPresentation()){clear();return false;}
    u8* pose=static_cast<u8*>(state.owner.locals);
    const PoseMatrix camera=field<PoseMatrix>(pose,0);
    PoseMatrix relative=state.relativeRoot;
    const float phase=GenericHolsterEase(float(clock_ms()-state.beganAt)/ActMs);
    const auto settings=GenericHolsterMakeParams(ActMs,10500,0,0,560,120,12,1,2);
    if(!PoseRigid(camera)||!GenericHolsterPose(relative,PoseIdentity(),phase,settings)){
        clear();
        return false;
    }
    lowered[0]=PoseMul(relative,camera);
    const u32 bones=FirstGearBone-1+state.partCount;
    for(u32 i=1;i<bones;++i)lowered[i]=held[i];
    state.ready=false;
    const u32 hash=RootBytesHash(pose,70*72);
    if(!DisplayLocalsPublish(skeleton,pose,state.owner.definitions,hash,1,bones,lowered,true)){
        clear();
        return false;
    }
    state.pending=DisplayPoseSerial();
    return true;
}

static void finishPalette(void* skeleton){
    const auto& o=state.owner;
    if(!state.playing||skeleton!=o.skeleton||!DisplayPoseCanEvaluate()||
       !state.pending||state.pending!=DisplayPoseSerial())return;
    state.pending=0;
    if(!active(o.actor)||!state.partCount||field<void*>(o.item,0x38)!=o.mesh||
       parts(o.mesh,o.item)!=state.partCount||method<void*>(o.actor,0x80)!=engine<void*>(0x71db50))return;
    const PoseMatrix* actorWorld=static_cast<const PoseMatrix*>(method<PtrMethod>(o.actor,0x80)(o.actor));
    const PoseMatrix* skeletonWorld=field<const PoseMatrix*>(skeleton,0x10);
    if(!actorWorld||!skeletonWorld||!PoseRigid(*actorWorld)){clear();return;}
    for(u32 i=0;i<state.partCount;++i){
        worldParts[i]=PoseMul(skeletonWorld[FirstGearBone+i],*actorWorld);
        if(!DisplayNativeLocalMatrix(worldParts[i]))return;
    }
    state.serial=DisplayPoseSerial();
    state.readyAt=clock_ms();
    state.ready=true;
}
} // namespace SwimEntryHolster

extern "C" void __cdecl BF2OESwimEntryGeometryEnable(unsigned bundledMeshVtable){
    SwimEntryHolster::meshVtable=bundledMeshVtable;
    SwimEntryHolster::clear();
}

extern "C" int __cdecl BF2OESwimEntryGeometryRead(bf2oe_swim_entry::Draw* output){
    using namespace SwimEntryHolster;
    if(!output||output->size!=sizeof(*output)||!state.ready||!active(state.owner.actor)||
       clock_ms()-state.readyAt>55u)return 0;
    *output={sizeof(*output),state.serial,state.owner.item,state.owner.mesh,
             worldParts[0].a,state.partCount};
    return 1;
}

// 5A7359: the unmodified IItemObject method is always called exactly once.
extern "C" __declspec(naked) void SwimEntryStowHook(){
    __asm {
        pushfd
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push dword ptr [ebp+28]
        push dword ptr [ebp+4]
        call SwimEntryHolster::entered
        add esp,8
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        mov edx,[eax]
        mov ecx,eax
        call dword ptr [edx+2ch]
        ret
    }
}

