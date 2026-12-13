#pragma once
#include "JetP1FuelPolicy.h"
#include "SwimVerticalPolicy.h"
// 4.3.0 test runtime. No position writes or automatic SP detection.
namespace JetP1 {
struct Control {
    u32 magic,version;
    volatile u32 enabled,requestedNonce,activeNonce,status;
    volatile u32 thrustFrames,deniedFrames,fuelMs,groundedFrames;
    volatile u32 actor,actorEpoch,lastMs,beforeY,afterY,jumpHeld;
};
typedef char ControlMustBe64Bytes[sizeof(Control)==64?1:-1];
struct State {
    u32 nonce,actor,actorEpoch,lastCapture,lastMs,lastBindingMs;
    u32 fuelMs,seenGround,jumpHeld,thrustRunMs,assistArmed,recovery,wasThrusting,coastMs;
    u32 exhausted,exhaustedAt,rechargeElapsedMs;
};
static State state={};
}
extern "C" volatile JetP1::Control JetP1Control={
    0x314A504A,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};
namespace JetP1 {
static u32 bits(float x){union B{float f;u32 u;}b;b.f=x;return b.u;}
static bool enabled(){return RuntimeConfig.version==RuntimeConfigVersion&&RuntimeConfig.jetpackEnabled==1&&
    RuntimeConfig.jetpackFuelMs>=2000&&RuntimeConfig.jetpackFuelMs<=20000&&
    RuntimeConfig.jetpackRechargeMs>=500&&RuntimeConfig.jetpackRechargeMs<=10000&&
    RuntimeConfig.jetpackRechargeDelayMs<=10000&&
    RuntimeConfig.jetpackRisePercent>=90&&RuntimeConfig.jetpackRisePercent<=150&&
    RuntimeConfig.jetpackHorizontalSpeed>=5&&RuntimeConfig.jetpackHorizontalSpeed<=16&&
    RuntimeConfig.jetpackTurnMs>=100&&RuntimeConfig.jetpackTurnMs<=450&&
    RuntimeConfig.jetpackFastFallAccel>=15&&RuntimeConfig.jetpackFastFallAccel<=50;}
static bool airborneControlActive(void* actor,u32 actorEpoch){
    return state.actor==(u32)actor&&state.actorEpoch==actorEpoch&&(state.wasThrusting||state.coastMs);
}
static void reset(u32 nonce){
    state.nonce=nonce;state.actor=state.actorEpoch=state.lastCapture=state.lastMs=0;
    state.lastBindingMs=state.fuelMs=state.seenGround=state.jumpHeld=state.thrustRunMs=state.assistArmed=state.recovery=state.wasThrusting=state.coastMs=0;
    state.exhausted=state.exhaustedAt=state.rechargeElapsedMs=0;
    ::JetP1Control.fuelMs=0;::JetP1Control.jumpHeld=0;
}
static bool suppressSkydive(void* actor){
    if(RuntimeConfig.version!=RuntimeConfigVersion||!actor||local_actor()!=actor||
       !LocalInfantryAccess::aliveAndControlled(actor))return false;
    AirborneP0::sample(AirborneP0::SkydiveSuppressed,field<void*>(actor,0x48),0);
    return true;
}
struct Wish {
    float x,z,side,forward,rightX,rightZ,forwardX,forwardZ;
    u32 status;
};
static bool worldWish(void* actor,Wish& w){
    w.x=w.z=w.side=w.forward=w.rightX=w.rightZ=w.forwardX=w.forwardZ=0.0f;
    w.status=0;
    void* root=field<void*>(actor,0x1d0);if(!root){w.status=1;return false;}
    void* holder=field<void*>(root,0);if(!holder){w.status=2;return false;}
    void* object=field<void*>(holder,0x10);if(!object){w.status=3;return false;}
    void* vt=field<void*>(object,0);if(!vt||!field<void*>(vt,0x0c)){w.status=4;return false;}
    typedef void* (__thiscall* Query)(void*,u32);
    void* comp=method<Query>(object,0x0c)(object,*engine<u32*>(0x91c16c));
    if(!comp){w.status=5;return false;}
    void* cvt=field<void*>(comp,0);if(!cvt||!field<void*>(cvt,0x80)){w.status=6;return false;}
    const float* matrix=(const float*)method<PtrMethod>(comp,0x80)(comp);
    if(!matrix){w.status=7;return false;}
    float rx=matrix[0],rz=matrix[2],fx=matrix[8],fz=matrix[10];
    float side=field<float>(actor,0x228),forward=field<float>(actor,0x22c);
    float rn=MovementMath::hspeed(rx,rz),fn=MovementMath::hspeed(fx,fz);
    if(!(rn==rn&&fn==fn&&side==side&&forward==forward)||
       rn<0.25f||rn>2.0f||fn<0.25f||fn>2.0f||
       side< -2.0f||side>2.0f||forward< -2.0f||forward>2.0f){w.status=8;return false;}
    rx/=rn;rz/=rn;fx/=fn;fz/=fn;
    float dot=rx*fx+rz*fz;if(dot>0.35f||dot< -0.35f){w.status=9;return false;}
    float wx=rx*side+fx*forward,wz=rz*side+fz*forward;
    float wn=MovementMath::hspeed(wx,wz);
    if(!(wn==wn)||wn<0.05f||wn>3.0f){w.status=10;return false;}
    w.x=wx/wn;w.z=wz/wn;w.side=side;w.forward=forward;
    w.rightX=rx;w.rightZ=rz;w.forwardX=fx;w.forwardZ=fz;w.status=11;
    return true;
}
static void binding(u32 action,bool primary,void* binding,void* device){
    if(action!=9||!primary||!enabled()||!binding||!device)return;
    if(field<u32>(device,0)!=0x912408)return;
    u32 key=(u32)field<u8>(binding,0x0c);
    if(key!=57)return;
    state.jumpHeld=field<u8>(device,0x18+key)?1u:0u;
    state.lastBindingMs=clock_ms();
    ::JetP1Control.jumpHeld=state.jumpHeld;
}
static void input(unsigned swimControls=0){
    volatile Control& ctl=::JetP1Control;
    if(!enabled()){
        if(state.nonce)reset(0);
        ctl.status=0;return;
    }
    u32 nonce=1;
    if(state.nonce!=nonce){reset(nonce);ctl.activeNonce=nonce;}
    const ActionCore::Frame& f=ActionCoreFrame;
    if(!f.captures||f.captures==state.lastCapture)return;
    state.lastCapture=f.captures;
    u32 now=f.input.now;
    u32 rawDt=state.lastMs?now-state.lastMs:33u;
    u32 dt=rawDt;
    state.lastMs=now;
    if(dt<15||dt>50)dt=33;
    ctl.lastMs=now;
    void* actor=local_actor();
    if(!actor||!f.facts.localInfantry||f.facts.actor!=(u32)actor||
       f.facts.inputBlocked||!LocalInfantryAccess::aliveAndControlled(actor)){
        state.seenGround=0;state.fuelMs=0;state.thrustRunMs=state.assistArmed=state.recovery=state.wasThrusting=state.coastMs=0;state.exhausted=state.exhaustedAt=state.rechargeElapsedMs=0;state.actor=state.actorEpoch=0;
        ++ctl.deniedFrames;ctl.status=2;ctl.fuelMs=0;return;
    }
    void* response=field<void*>(actor,0x48);
    void* physics=field<void*>(actor,0x44);
    if(!response||!physics||PhysicsAccess::swim(actor,response)){
        state.seenGround=0;state.fuelMs=0;state.thrustRunMs=state.assistArmed=state.recovery=state.wasThrusting=state.coastMs=0;state.exhausted=state.exhaustedAt=state.rechargeElapsedMs=0;++ctl.deniedFrames;ctl.status=3;ctl.fuelMs=0;return;
    }
    if(state.actor!=(u32)actor||state.actorEpoch!=f.facts.actorEpoch){
        state.actor=(u32)actor;state.actorEpoch=f.facts.actorEpoch;
        state.seenGround=0;state.fuelMs=0;state.thrustRunMs=state.assistArmed=state.recovery=state.wasThrusting=state.coastMs=0;state.exhausted=state.exhaustedAt=state.rechargeElapsedMs=0;
    }
    ctl.actor=(u32)actor;ctl.actorEpoch=f.facts.actorEpoch;
    bool grounded=field<u8>(response,0xfa)!=0;
    if(grounded){
        state.thrustRunMs=state.assistArmed=state.recovery=state.wasThrusting=state.coastMs=0;
        ++ctl.groundedFrames;
        if(field<u8>(response,0xf9)!=0){
            u32 capacity=RuntimeConfig.jetpackFuelMs;
            if(!state.seenGround){state.fuelMs=capacity;state.exhausted=state.exhaustedAt=state.rechargeElapsedMs=0;}
            else if(state.fuelMs<capacity){
                u32 step=JetP1FuelPolicy::rechargeStep(rawDt);
                if(state.exhausted){
                    if(JetP1FuelPolicy::delayElapsed(now,state.exhaustedAt,RuntimeConfig.jetpackRechargeDelayMs)){
                        u32 elapsed=state.rechargeElapsedMs+step;
                        state.rechargeElapsedMs=elapsed<RuntimeConfig.jetpackRechargeMs?elapsed:RuntimeConfig.jetpackRechargeMs;
                        state.fuelMs=JetP1FuelPolicy::fuelAfterExhaustion(capacity,RuntimeConfig.jetpackRechargeMs,state.rechargeElapsedMs);
                        if(state.fuelMs>=capacity)state.exhausted=state.exhaustedAt=state.rechargeElapsedMs=0;
                    }
                }else{
                    u32 fuel=state.fuelMs+(capacity*step)/RuntimeConfig.jetpackRechargeMs;
                    state.fuelMs=fuel<capacity?fuel:capacity;
                }
            }
            state.seenGround=1;
        }
        ctl.fuelMs=state.fuelMs;ctl.status=4;return;
    }
    if(!state.seenGround){++ctl.deniedFrames;ctl.status=5;return;}
    if(VaultOwnsJump(actor)){ctl.status=state.fuelMs?6:7;ctl.fuelMs=state.fuelMs;return;}
    bool crouch=!(swimControls&SwimVerticalPolicy::Crouch)&&ActionCore::down(f.input,38);
    bool prone=!(swimControls&SwimVerticalPolicy::Prone)&&ActionCore::down(f.input,37);
    bool fastFall=state.assistArmed&&(crouch||prone);
    bool jumpActive=!(swimControls&SwimVerticalPolicy::Rise)&&state.jumpHeld&&state.lastBindingMs&&now-state.lastBindingMs<=100&&
                    !crouch&&!prone&&state.fuelMs;
    if(!jumpActive&&!fastFall&&!state.wasThrusting&&!state.coastMs){
        ctl.status=state.fuelMs?6:7;ctl.fuelMs=state.fuelMs;return;
    }
    float x,y,z;
    if(!PhysicsAccess::readVelocity(physics,x,y,z)){++ctl.deniedFrames;ctl.status=8;return;}
    void* vt=field<void*>(physics,0);
    if(!vt||field<void*>(vt,0x6c)!=engine<void*>(0x6f37d0)){
        ++ctl.deniedFrames;ctl.status=9;return;
    }
    typedef void (__thiscall* AddVelocity)(void*,const float*);
    float seconds=(float)dt/1000.0f;
    if(fastFall){
        state.thrustRunMs=state.recovery=state.wasThrusting=state.coastMs=0;
        float deltaY=-(float)RuntimeConfig.jetpackFastFallAccel*seconds;
        if(y<=-15.0f){ctl.status=15;return;}
        if(y+deltaY< -15.0f)deltaY=-15.0f-y;
        float delta[3]={0.0f,deltaY,0.0f};
        method<AddVelocity>(physics,0x6c)(physics,delta);
        ctl.status=13;ctl.beforeY=bits(y);ctl.afterY=bits(y+deltaY);
        AirborneP0::sample(AirborneP0::FastFall,response,delta,crouch?38u:37u,dt,state.fuelMs);
        return;
    }
    if(!jumpActive){
        if(state.wasThrusting&&state.assistArmed&&y>0.0f)state.coastMs=300;
        state.thrustRunMs=state.recovery=state.wasThrusting=0;
        if(state.coastMs&&y>0.0f){
            float deltaY=-26.0f*seconds;
            if(y+deltaY<0.0f)deltaY=-y;
            state.coastMs=state.coastMs>dt?state.coastMs-dt:0;
            float delta[3]={0.0f,deltaY,0.0f};
            method<AddVelocity>(physics,0x6c)(physics,delta);
            ctl.status=14;ctl.beforeY=bits(y);ctl.afterY=bits(y+deltaY);
            AirborneP0::sample(AirborneP0::CoastBrake,response,delta,dt,state.coastMs);
            return;
        }
        state.coastMs=0;ctl.status=state.fuelMs?6:7;ctl.fuelMs=state.fuelMs;return;
    }
    state.coastMs=0;
    if(!state.wasThrusting)state.recovery=y<4.0f?1u:0u;
    if(y>=4.0f)state.recovery=0;
    if(y>=8.0f){ctl.status=10;return;}
    if(!state.assistArmed){state.thrustRunMs+=dt;if(state.thrustRunMs>=150u)state.assistArmed=1;}
    float riseAccel=state.recovery?28.0f*(float)RuntimeConfig.jetpackRisePercent/100.0f:(state.assistArmed?20.0f*(float)RuntimeConfig.jetpackRisePercent/100.0f:14.0f);
    float deltaY=riseAccel*seconds;
    // Brake downward motion first. A low-speed midair restart then gains
    // enough upward acceleration to climb instead of hovering near Y=0.
    if(y<0.0f){
        float brakingSeconds=(-y)/40.0f;
        deltaY=brakingSeconds>=seconds?40.0f*seconds:-y+riseAccel*(seconds-brakingSeconds);
    }
    if(y+deltaY>8.0f)deltaY=8.0f-y;
    if(deltaY<=0.0f){ctl.status=10;return;}
    // Follow BF2's own view-relative movement basis and target velocity.
    // Damp old momentum, including when direction input is released.
    float deltaX=0.0f,deltaZ=0.0f;
    float forward=ActionCore::valid(f.input,3)?ActionCore::value(f.input,3):0.0f;
    float side=ActionCore::valid(f.input,0)?ActionCore::value(f.input,0):0.0f;
    if(state.assistArmed){
        bool known=!f.facts.moving;
        float targetX=0.0f,targetZ=0.0f;
        if(f.facts.moving){
            Wish wish={};known=worldWish(actor,wish);
            if(known){targetX=wish.x*(float)RuntimeConfig.jetpackHorizontalSpeed;targetZ=wish.z*(float)RuntimeConfig.jetpackHorizontalSpeed;}
            float target[3]={targetX,0.0f,targetZ};
            AirborneP0::sample(AirborneP0::JetWish,response,target,
                bits(wish.side),bits(wish.forward),bits(wish.rightX),bits(wish.rightZ),
                bits(wish.forwardX),bits(wish.forwardZ),wish.status,dt);
        }
        if(known){
            float alpha=(float)dt/((float)RuntimeConfig.jetpackTurnMs+(float)dt);
            deltaX=(targetX-x)*alpha;deltaZ=(targetZ-z)*alpha;
            float change=MovementMath::hspeed(deltaX,deltaZ),limit=45.0f*seconds;
            if(change>limit){float scale=limit/change;deltaX*=scale;deltaZ*=scale;}
        }
    }
    float delta[3]={deltaX,deltaY,deltaZ};
    // Consume fuel before the native call so a partial attempt cannot retry.
    state.wasThrusting=1;
    u32 fuelBefore=state.fuelMs;
    state.fuelMs=fuelBefore>dt?fuelBefore-dt:0;
    if(fuelBefore&&!state.fuelMs){state.exhausted=1;state.exhaustedAt=now;state.rechargeElapsedMs=0;}
    ctl.fuelMs=state.fuelMs;ctl.beforeY=bits(y);
    method<AddVelocity>(physics,0x6c)(physics,delta);
    float ax,ay,az;
    if(!PhysicsAccess::readVelocity(physics,ax,ay,az)){
        ++ctl.deniedFrames;ctl.status=11;return;
    }
    ctl.afterY=bits(ay);++ctl.thrustFrames;ctl.status=12;
    AirborneP0::sample(AirborneP0::Thrust,response,delta,bits(y),bits(ay),state.fuelMs,dt,
                       bits(side),bits(forward),state.assistArmed);
}
}
