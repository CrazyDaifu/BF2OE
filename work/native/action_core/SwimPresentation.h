#pragma once

#include "PresentationClock.h"
#include "DirectBafValidation.h"
#include "SwimAnimationData.h"
#include "SwimArmDepthPolicy.h"
#include "SwimPresentationState.h"
#include "../../../lens-mvp/source/swim_scene_sample.hpp"

extern "C" int __cdecl BF2OESwimSceneRead(bf2oe_swim_scene::Sample*);
namespace SwimRuntime { static bool enabled(); }

// The Soldier hierarchy runs after its native graph(s) have applied the pose.
// We borrow only the two arm chains of the verified local 1P Soldier.
namespace SwimPresentation {
static constexpr u32 FirstArmBone=2, ArmBones=52;
static constexpr u32 EnterMs=290, RecoverMs=180, TransitionMs=150;
enum Gait { Still, Forward, Backward, Sprint, Dive };

struct Resource {const char* bytes;u32 length;};
static constexpr Resource sources[]={
    {SwimAnimationData::still,sizeof(SwimAnimationData::still)-1},
    {SwimAnimationData::forward,sizeof(SwimAnimationData::forward)-1},
    {SwimAnimationData::backward,sizeof(SwimAnimationData::backward)-1},
    {SwimAnimationData::sprint,sizeof(SwimAnimationData::sprint)-1},
    {SwimAnimationData::dive,sizeof(SwimAnimationData::dive)-1},
};

struct Transform {PoseQuat rotation;float position[3];};
struct Frame {int number;Transform bones[ArmBones];};
struct Clip {GestureBafData data;GestureBafTrack tracks[ArmBones];Frame frames[2];bool attempted;};
static Clip clips[5]={0};

// Prepare the same bounded v4 track descriptors used by the native samplers.
static bool prepare(Clip& clip,const Resource& source){
    if(clip.attempted)return clip.data.frames!=0;
    clip.attempted=true;
    const u8* bytes=reinterpret_cast<const u8*>(source.bytes);
    DirectBafInfo info;
    if(!DirectBafValidate(bytes,source.length,info)||info.tracks!=ArmBones||
       info.maximumBone!=FirstArmBone+ArmBones-1||info.frames<2)return false;
    DirectBaf::Cursor cursor={bytes+6,source.length-6};
    for(u32 bone=0;bone<ArmBones;++bone){
        unsigned id=0;
        if(!cursor.Read(2,id)||id!=bone+FirstArmBone)return false;
    }
    unsigned frames=0,precision=0;
    if(!cursor.Read(4,frames)||!cursor.Read(1,precision))return false;
    for(auto& track:clip.tracks){
        unsigned capacity=0;
        if(!cursor.Read(2,capacity))return false;
        for(u32 channel=0;channel<7;++channel){
            unsigned words=0;
            DirectBaf::Cursor data;
            if(!cursor.Read(2,words)||!cursor.TakeChannel(words,data))return false;
            if(!channel)track.data=data.bytes;
            else {
                const u32 offset=static_cast<u32>(data.bytes-track.data);
                if(offset/2>65535)return false;
                track.offset[channel-1]=static_cast<unsigned short>(offset/2);
            }
        }
    }
    clip.frames[0].number=clip.frames[1].number=-1;
    clip.data={static_cast<unsigned short>(frames),0,static_cast<u8>(precision),clip.tracks};
    return true;
}

static const Frame* frameAt(Clip& clip,u32 number){
    Frame& frame=clip.frames[number&1u];
    if(frame.number==static_cast<int>(number))return &frame;
    frame.number=-1;
    typedef void (__thiscall* Sample)(void*,u32,u32,void*);
    for(u32 bone=0;bone<ArmBones;++bone){
        Transform& result=frame.bones[bone];
        engine<Sample>(0x7ffe50)(&clip.data,bone,number,&result.rotation);
        engine<Sample>(0x7ffea0)(&clip.data,bone,number,result.position);
        const auto& q=result.rotation;
        const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        if(!(norm>.98f&&norm<1.02f))return 0;
        for(float value:result.position)if(!(value>=-10&&value<=10))return 0;
        result.rotation=PoseUnit(result.rotation);
    }
    frame.number=static_cast<int>(number);
    return &frame;
}

static bool takePose(Gait gait,float phase,PoseMatrix* output){
    if(!(phase>=0&&phase<=1))return false;
    Clip& clip=clips[gait];
    if(!prepare(clip,sources[gait]))return false;
    const u32 last=clip.data.frames-1;
    const float sample=phase*last;
    const u32 first=static_cast<int>(sample);
    const float alpha=sample-first;
    const Frame* a=frameAt(clip,first);
    const Frame* b=alpha>0?frameAt(clip,first+1):a;
    if(!a||!b)return false;
    typedef void (__thiscall* Matrix)(PoseQuat*,PoseMatrix*);
    for(u32 bone=0;bone<ArmBones;++bone){
        const Transform& l=a->bones[bone];
        const Transform& r=b->bones[bone];
        PoseQuat q=alpha>0?PoseSlerp(l.rotation,r.rotation,alpha):l.rotation;
        output[bone]=PoseIdentity();
        engine<Matrix>(0x6d9180)(&q,&output[bone]); // BAF's stored rotation convention.
        for(u32 i=0;i<3;++i)output[bone].a[12+i]=l.position[i]+(r.position[i]-l.position[i])*alpha;
    }
    return true;
}

static void copyPose(PoseMatrix* destination,const PoseMatrix* source){
    for(u32 i=0;i<ArmBones;++i)destination[i]=source[i];
}
static void mixPose(PoseMatrix* destination,const PoseMatrix* from,const PoseMatrix* to,float weight){
    if(weight<=0){copyPose(destination,from);return;}
    if(weight>=1){copyPose(destination,to);return;}
    for(u32 i=0;i<ArmBones;++i)destination[i]=RootArmInterpolate(from[i],to[i],weight);
}

// Frame zero of M16's native 1P stand supplied the authored torus-to-camera
// transform. Rebase the two shoulder roots from that space into the current torus.
static constexpr PoseMatrix authorBasis={{
    1,0,0,0, 0,.9992322f,.0391791f,0,
    0,-.0391791f,.9992322f,0, .0239883f,-.1477751f,.0379051f,1
}};
static PoseMatrix low[ArmBones],target[ArmBones],alternate[ArmBones];
static bool lowReady=false;
static bool initializeLowPose(){
    if(lowReady)return true;
    if(!takePose(Still,0,low))return false;
    const PoseMatrix inverse=PoseInv(authorBasis);
    for(u32 collar=0;collar<ArmBones;collar+=ArmBones/2)
        for(u32 axis=0;axis<3;++axis)low[collar].a[12+axis]-=.24f*inverse.a[4+axis];
    lowReady=true;
    return true;
}

struct Owner {
    void *actor,*player,*view,*skeleton,*local,*definitions,*kit;
    u32 entity,epoch;
    bool sameRig(const Owner& o) const {
        return actor==o.actor&&player==o.player&&view==o.view&&skeleton==o.skeleton&&
            local==o.local&&definitions==o.definitions&&kit==o.kit&&entity==o.entity;
    }
};
struct State {
    Owner owner;
    Gait gait;
    u32 lastAt,diveEdge,diveAt,blendAt,blendMs;
    bool diving,recovering;
    float phase,rise,shore,lastArmWeight;
    PresentationTime::State visualClock;
    float blendElapsed,diveElapsed;
    PoseMatrix shown[ArmBones],blendFrom[ArmBones];
};
static State state={0};

// This is only used in the verified 1P render scope. It does not submit
// Soldier input or call the native weapon enable/disable methods.
static bool stowed(void* actor,bool enteringOrWet){
    const u32 slot=field<u32>(actor,0x1e0);
    if(slot==0xffffffffu)return true;
    if(enteringOrWet&&!field<u8>(actor,0x3c4))return false;
    // Read the same selected ItemContainer entry as 61F6DF-61F709.
    // The PCO indexed weapon cache can still contain a different active gun.
    void* items=(u8*)actor+0x158;
    if(field<void*>(items,0)!=engine<void*>(0x8e7f50))return false;
    typedef void* (__thiscall* Selected)(void*,u32);
    void* item=method<Selected>(items,0x14)(items,slot);
    return !item||(field<u8>(item,4)&1)!=0;
}

static bool nativeSwimPose(void* actor){
    return field<u8>(actor,0x2d4)!=0||field<u32>(actor,0x230)==3;
}

static float armDepthWeight(){
    bf2oe_swim_scene::Sample sample{sizeof(sample),0,0,0.f};
    return BF2OESwimSceneRead(&sample)==1?
        SwimArmDepthPolicy::weight(sample.diveActive,sample.eyeDepthMetres):0.f;
}

static int __cdecl showNativeArms(void* actor,u32 hideForHeldDevice){
    if(hideForHeldDevice||!SwimRuntime::enabled()||!actor||actor!=local_actor()||
       !nativeSwimPose(actor)||field<u32>(actor,0x2b8)||field<void*>(actor,0x1f4)||
       !field<void*>(actor,0x38)||!LocalInfantryAccess::aliveAndControlled(actor)||
       !VaultPresentation::firstPersonView(LocalInfantryAccess::currentLocalPlayer(),actor)||
       !stowed(actor,true))return 0;
    SwimEntryHolster::confirmStowed(actor);
    if(armDepthWeight()<=0.f&&!SwimEntryHolster::active(actor))return 0;
    return GestureLocalSkeletonProfile(actor,field<void*>(actor,0x288),false,true);
}

static Gait gaitOf(void* actor){
    const float forward=field<float>(actor,0x22c),side=field<float>(actor,0x228);
    if(!(forward>=-1.25f&&forward<=1.25f&&side>=-1.25f&&side<=1.25f))return Still;
    if(forward<-.08f)return Backward;
    if(forward<=.08f&&side>=-.08f&&side<=.08f)return Still;
    return field<u32>(actor,0x2d8)==6?Sprint:Forward;
}

static void switchToward(const PoseMatrix* from,u32 now,u32 duration){
    copyPose(state.blendFrom,from);
    state.blendAt=now;state.blendMs=duration;state.blendElapsed=0;
}
static void begin(const Owner& owner,Gait gait,u32 now){
    state.owner=owner;state.lastAt=now;state.gait=gait;
    PresentationTime::Begin(state.visualClock,now,display_scope.serial,true);
    state.phase=state.rise=state.shore=0;state.diveAt=state.diveEdge=0;
    state.lastArmWeight=0;
    state.diving=state.recovering=false;
    switchToward(low,now,EnterMs);
}
static float approach(float value,bool on,float step){
    return MovementMath::clamp01(value+(on?step:-step));
}

static bool swimmingPose(const SwimPresentationState& current,Gait gait,u32 now,float elapsed){
    if(!state.recovering){
        const Clip& old=clips[state.gait];
        if(old.data.frames>=2)state.phase+=elapsed*.024f/(old.data.frames-1);
        if(state.phase>=1)state.phase-=static_cast<int>(state.phase);
    }
    const bool cancelled=state.diving&&current.intent>=0;
    if(state.recovering||state.gait!=gait||cancelled)switchToward(state.shown,now,TransitionMs);
    state.recovering=false;state.gait=gait;
    state.rise=approach(state.rise,current.intent>0,elapsed/180.f);
    state.shore=approach(state.shore,current.nearShore,elapsed/160.f);

    if(cancelled||now-state.diveAt>=1000u)state.diving=false;
    if(state.diving)state.diveElapsed+=elapsed;
    if(current.intent<0&&current.diveEdge&&current.diveEdge!=state.diveEdge){
        state.diveAt=now;state.diveElapsed=0;state.diving=true;state.diveEdge=current.diveEdge;
    }
    if(!takePose(gait,state.phase,target))return false;
    if(state.rise>0&&gait!=Still){
        if(!takePose(Still,state.phase,alternate))return false;
        mixPose(target,target,alternate,.65f*MovementMath::smooth(state.rise));
    }
    if(state.diving){
        const float elapsed=state.diveElapsed<1000.f?state.diveElapsed:1000.f;
        const float weight=MovementMath::smooth(elapsed/180)*MovementMath::smooth((1000-elapsed)/230);
        if(weight>0){
            if(!takePose(Dive,elapsed/1000,alternate))return false;
            mixPose(target,target,alternate,weight);
        }
    }
    if(state.shore>0)mixPose(target,target,low,.72f*MovementMath::smooth(state.shore));
    return true;
}

static bool postBlend(void* skeleton,void* actor,u32 caller){
    if(!SwimRuntime::enabled()){state.owner.actor=0;return false;}
    if(!actor||!skeleton||caller!=(u32)RootHierarchyReturnAddress||
       !DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton)return false;
    const bool nativeSwimming=nativeSwimPose(actor);
    if(!nativeSwimming&&!state.owner.actor)return false;
    if(actor!=local_actor())return false;
    if(field<u32>(actor,0x2b8)||field<void*>(actor,0x1f4)||
       field<void*>(actor,0x288)!=skeleton||!LocalInfantryAccess::aliveAndControlled(actor)){
        state.owner.actor=0;return false;
    }
    void* player=LocalInfantryAccess::currentLocalPlayer();
    void* view=VaultPresentation::firstPersonView(player,actor);
    if(!view||!stowed(actor,nativeSwimming)){state.owner.actor=0;return false;}

    SwimPresentationState current={};
    const float armWeight=nativeSwimming?armDepthWeight():1.f;
    if(nativeSwimming&&armWeight>0.f)SwimPresentationInput(actor,current);
    const u32 now=clock_ms();
    const Owner owner={actor,player,view,skeleton,field<void*>(skeleton,4),field<void*>(skeleton,8),
        field<void*>(actor,0x1f0),field<u32>(actor,0x10),current.actorEpoch};
    if(!owner.local||!owner.definitions||FirstPersonRig::remapped(owner.definitions)||field<u32>(skeleton,0x14)!=70){
        state.owner.actor=0;return false;
    }
    const bool same=state.owner.sameRig(owner)&&now-state.lastAt<=330u;
    const bool surfacing=nativeSwimming&&armWeight<=0.f;
    // One high-resolution delta per hierarchy. Wall time still owns expiry.
    const bool changedEpoch=owner.epoch&&state.owner.epoch&&state.owner.epoch!=owner.epoch;
    const float delta=same&&!changedEpoch&&!surfacing?
        PresentationTime::Step(state.visualClock,now,display_scope.serial,true):0.f;
    if(state.blendMs)state.blendElapsed+=delta;
    if(surfacing){
        // The Soldier update can use the last camera sample. If its
        // visibility survives into this draw, keep the arms below view.
        state.owner.actor=0;
        if(!(field<u32>(actor,4)&2u)||!GestureLocalSkeletonProfile(actor,skeleton,false,true)||
           !initializeLowPose())return false;
        copyPose(target,low);
    }else if(nativeSwimming){
        if(!same||changedEpoch){
            if(!GestureLocalSkeletonProfile(actor,skeleton,false,true)||!initializeLowPose()){
                state.owner.actor=0;return false;
            }
            begin(owner,gaitOf(actor),now);
        }else if(owner.epoch)state.owner.epoch=owner.epoch;
        if(!swimmingPose(current,gaitOf(actor),now,delta)){
            state.owner.actor=0;return false;
        }
    }else {
        if(!same||changedEpoch){state.owner.actor=0;return false;}
        if(!state.recovering){
            mixPose(alternate,low,state.shown,state.lastArmWeight);
            switchToward(alternate,now,RecoverMs);
            state.recovering=true;state.diving=false;
        }
        if(now-state.blendAt>=RecoverMs){state.owner.actor=0;return false;}
        copyPose(target,low);
    }

    if(!surfacing&&state.blendMs){
        const float age=state.blendElapsed;
        if(age>=state.blendMs||now-state.blendAt>=state.blendMs)state.blendMs=0;
        else mixPose(target,state.blendFrom,target,MovementMath::smooth(age/static_cast<float>(state.blendMs)));
    }
    u8* locals=static_cast<u8*>(owner.local);
    for(u32 bone=FirstArmBone;bone<FirstArmBone+ArmBones;++bone){
        u8* slot=locals+bone*72;
        if(field<void*>(slot,64)||slot[68]!=255||slot[69]!=1){
            state.owner.actor=0;return false;
        }
    }
    const PoseMatrix camera=field<PoseMatrix>(locals,0),torus=field<PoseMatrix>(locals,72);
    if(!PoseRigid(camera)||!PoseRigid(torus)){state.owner.actor=0;return false;}
    const PoseMatrix compensation=PoseMul(authorBasis,PoseMul(camera,PoseInv(torus)));
    const u32 hash=RootBytesHash(locals,70*72);
    mixPose(alternate,low,target,armWeight);
    // Keep state.shown in author space. Only convert the final display copy.
    for(u32 collar=0;collar<ArmBones;collar+=ArmBones/2){
        alternate[collar]=PoseMul(alternate[collar],compensation);
        const u32 first=FirstArmBone+collar;
        if(!ArmRetarget::apply(alternate+collar,locals+first*72,FirstPersonRig::armMask(owner.definitions,first),1.f)){
            state.owner.actor=0;return false;
        }
    }
    if(!DisplayLocalsPublish(skeleton,locals,owner.definitions,hash,FirstArmBone,ArmBones,alternate)){
        state.owner.actor=0;return false;
    }
    if(gesture_session.active)GestureCancel(7);
    if(surfacing)return true;
    copyPose(state.shown,target);
    state.lastArmWeight=armWeight;
    state.lastAt=now;
    return true;
}

// At 5ABC9C the native first-person stow branch clears the Soldier's visible
// bit for this update. Keep the flag setter and change only its two masks.
extern "C" __declspec(naked) void SwimArmVisibilityHook(){
    __asm {
        pushfd
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        mov ecx,[ebp+8]
        movzx ecx,byte ptr [ecx-2]
        push ecx
        push dword ptr [ebp+4]
        call showNativeArms
        add esp,8
        mov [ebp+28],eax
        fxrstor [esp]
        mov esp,ebp
        popad
        test eax,eax
        jz nativeHide
        popfd
        pop eax
        push 0
        push 2
        jmp continueNative
    nativeHide:
        popfd
        pop eax
        push 2
        push 0
    continueNative:
        push eax
        mov eax,[esi]
        ret
    }
}
} // namespace SwimPresentation
