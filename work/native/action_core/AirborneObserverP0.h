#pragma once
// Temporary 4.2.0 P0 observer. Reads existing local Soldier state only.
// Disabled by default. A diagnostic reader may arm it only for an SP session.

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

namespace AirborneP0 {
enum Event { Input=1, SubmitPre=2, SubmitPost=3, ConsumePost=4, DamagePost=5, ConsumePre=6, Binding9=7, Binding38=9, Thrust=8, SkydiveSuppressed=10, JetWish=12, FastFall=13, CoastBrake=14 };
enum { Capacity=4096, Magic=0x304a5041 };
struct Row {
    volatile u32 sequence;
    u32 event,ms,actor,physics,response,actorEpoch,inputSerial;
    u32 flags,currentStance,requestedStance,contact;
    u32 velocityX,velocityY,velocityZ,submitX,submitY,submitZ;
    u32 captureCount,reserved,extra0,extra1,extra2,extra3,extra4,extra5,extra6,extra7;
};
typedef char RowMustBe112Bytes[sizeof(Row)==112?1:-1];
struct OtherSlot { volatile u32 pointer,count; };
struct Trace {
    u32 magic,version,rowSize,capacity;
    volatile u32 enabled,writeSequence,dropped,reserved;
    volatile u32 submitTotal,submitLocal,submitOther,submitNull,submitNoActor;
    volatile u32 submitWhileAir,submitLocalAir,submitOtherWhileAir;
    volatile u32 consumeTotal,consumeLocal;
    volatile u32 holdInputTotal,holdInputNoActor,holdInputBlocked,holdInputNonInfantry;
    volatile u32 noManager,noPlayer,playerInactive,noActorObject,noType,typeMismatch;
    OtherSlot other[32];
    Row rows[Capacity];
};
typedef char HeaderMustBe368Bytes[sizeof(Trace)-sizeof(Row)*Capacity==368?1:-1];
}
extern "C" volatile AirborneP0::Trace AirborneP0Trace={
    AirborneP0::Magic,8,sizeof(AirborneP0::Row),AirborneP0::Capacity,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,{},{}
};

namespace AirborneP0 {
static bool active(){return ::AirborneP0Trace.enabled==1;}
static u32 bits(float value){union Bits{float f;u32 u;} v;v.f=value;return v.u;}
static void sample(Event event,void* response,const float* submit,u32 extra0=0,u32 extra1=0,u32 extra2=0,u32 extra3=0,u32 extra4=0,u32 extra5=0,u32 extra6=0,u32 extra7=0){
    volatile Trace& trace=::AirborneP0Trace;
    if(trace.enabled!=1)return;
    const ActionCore::Frame& frame=ActionCoreFrame;
    void* actor=local_actor();
    if(!actor||!frame.facts.localInfantry||frame.facts.actor!=(u32)actor)return;
    if(response&&field<void*>(actor,0x48)!=response)return;
    if(!response)response=field<void*>(actor,0x48);
    void* physics=field<void*>(actor,0x44);
    float vx=0.0f,vy=0.0f,vz=0.0f;
    bool velocityKnown=PhysicsAccess::readVelocity(physics,vx,vy,vz);
    u32 flags=0;
    if(ActionCore::down(frame.input,9))flags|=1u;
    if(ActionCore::down(frame.input,38))flags|=2u;
    if(frame.facts.inputBlocked)flags|=4u;
    if(frame.facts.alive)flags|=8u;
    if(velocityKnown)flags|=16u;
    if(PhysicsAccess::swim(actor,response))flags|=32u;
    u32 next=trace.writeSequence+1;
    Row& row=const_cast<Row&>(trace.rows[(next-1)&(Capacity-1)]);
    row.sequence=0;_ReadWriteBarrier();
    row.event=event;row.ms=clock_ms();row.actor=(u32)actor;
    row.physics=(u32)physics;row.response=(u32)response;
    row.actorEpoch=frame.facts.actorEpoch;row.inputSerial=frame.input.serial;
    row.flags=flags;
    row.currentStance=field<u32>(actor,0x230);
    row.requestedStance=field<u32>(actor,0x234);
    row.contact=response?((u32)field<u8>(response,0xf9)|((u32)field<u8>(response,0xfa)<<8)|((u32)field<u8>(response,0xfb)<<16)):0;
    row.velocityX=bits(vx);row.velocityY=bits(vy);row.velocityZ=bits(vz);
    row.submitX=submit?bits(submit[0]):0;row.submitY=submit?bits(submit[1]):0;row.submitZ=submit?bits(submit[2]):0;
    row.captureCount=frame.captures;row.reserved=0;
    row.extra0=extra0;row.extra1=extra1;row.extra2=extra2;row.extra3=extra3;
    row.extra4=extra4;row.extra5=extra5;
    row.extra6=extra6;row.extra7=extra7;
    _ReadWriteBarrier();row.sequence=next;trace.writeSequence=next;
    if(next>Capacity)++trace.dropped;
}
// Mirror local_actor() for diagnosis; keep all gameplay code on the original lookup.
// The reason is counted only while this diagnostic observer is armed.
static void* probeLocalActor(u32& reason){
    reason=0;
    void* manager=*engine<void**>(0xa08f60);
    if(!manager){reason=1;return 0;}
    void* player=method<PtrMethod>(manager,0x30)(manager);
    if(!player){reason=2;return 0;}
    if(!method<BoolMethod>(player,0x184)(player)){reason=3;return 0;}
    void* actor=method<PtrMethod>(player,0x44)(player);
    if(!actor){reason=4;return 0;}
    void* type=field<void*>(actor,0x14);
    if(!type){reason=5;return 0;}
    if(method<IntMethod>(type,0x10)(type)!=*engine<u32*>(0x91c240)){reason=6;return 0;}
    return actor;
}
static void input(){
    volatile Trace& trace=::AirborneP0Trace;
    if(trace.enabled!=1)return;
    ++trace.holdInputTotal;
    const ActionCore::Frame& frame=ActionCoreFrame;
    u32 reason=0;
    void* actor=probeLocalActor(reason);
    if(!actor)++trace.holdInputNoActor;
    if(reason==1)++trace.noManager;
    if(reason==2)++trace.noPlayer;
    if(reason==3)++trace.playerInactive;
    if(reason==4)++trace.noActorObject;
    if(reason==5)++trace.noType;
    if(reason==6)++trace.typeMismatch;
    if(frame.facts.inputBlocked)++trace.holdInputBlocked;
    if(actor&&(!frame.facts.localInfantry||frame.facts.actor!=(u32)actor))++trace.holdInputNonInfantry;
    const ActionCore::InputSnapshot& input=ActionCoreFrame.input;
    sample(Input,0,0,ActionCore::valid(input,9)?1u:0u,input.words[9],
           ::AirborneP0Trace.submitTotal,::AirborneP0Trace.submitWhileAir);
}
static void binding(u32 action,bool primary,bool down,void* map,const void* binding,void* device){
    if((action!=9&&action!=38)||!active())return;
    u32 vtable=device?field<u32>(device,0):0;
    u32 key=binding?(u32)field<u8>((void*)binding,0x0c):0xffffffffu;
    u32 state=0;
    if(primary&&binding&&device&&vtable==0x912408){
        u32 current=(u32)field<u8>(device,0x18+key);
        u32 previous=(u32)field<u8>(device,0x118+key);
        state=0x10000u|(previous<<8)|current;
    }
    sample(action==9?Binding9:Binding38,0,0,primary?1u:2u,down?1u:0u,
           binding?field<u32>((void*)binding,0x28):0,(u32)map,
           (u32)device,vtable,key,state);
}
static void observeOther(void* response){
    if(!response)return;
    volatile Trace& trace=::AirborneP0Trace;
    for(u32 i=0;i<32;i++){
        volatile OtherSlot& slot=trace.other[i];
        if(slot.pointer==(u32)response){++slot.count;return;}
        if(!slot.pointer){slot.pointer=(u32)response;slot.count=1;return;}
    }
    ++trace.reserved; // other-pointer histogram capacity exceeded
}
static void submitPre(void* response,const float* vector){
    volatile Trace& trace=::AirborneP0Trace;
    if(trace.enabled!=1)return;
    ++trace.submitTotal;
    void* actor=local_actor();
    const ActionCore::Frame& frame=ActionCoreFrame;
    if(!actor||!frame.facts.localInfantry||frame.facts.actor!=(u32)actor){++trace.submitNoActor;return;}
    void* localResponse=field<void*>(actor,0x48);
    bool air=localResponse&&field<u8>(localResponse,0xfa)==0;
    if(air)++trace.submitWhileAir;
    if(!response)++trace.submitNull;
    if(response&&response==localResponse){++trace.submitLocal;if(air)++trace.submitLocalAir;}
    else {++trace.submitOther;if(air){++trace.submitOtherWhileAir;observeOther(response);}}
    sample(SubmitPre,response,vector);
}
static void submitPost(void* response,const float* vector){sample(SubmitPost,response,vector);}
static void consumePre(void* response){
    volatile Trace& trace=::AirborneP0Trace;
    if(trace.enabled!=1)return;
    ++trace.consumeTotal;
    void* actor=local_actor();
    if(actor&&ActionCoreFrame.facts.localInfantry&&ActionCoreFrame.facts.actor==(u32)actor&&
       response==field<void*>(actor,0x48))++trace.consumeLocal;
    sample(ConsumePre,response,0);
}
static void consumePost(void* response){sample(ConsumePost,response,0);}
static void damagePost(void* armor,float amount,float before,float after){
    if(!active()||!armor||field<void*>(armor,0x0c)!=local_actor())return;
    float damage[3]={amount,before,after};
    void* actor=local_actor();
    sample(DamagePost,actor?field<void*>(actor,0x48):0,damage);
}
} // namespace AirborneP0
