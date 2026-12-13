#pragma once
// Stateless native access; no action state or SlideEnabled dependency.
namespace MovementMath {
static u32 fbits(float v){union B{float f;u32 u;}b;b.f=v;return b.u;}
static float hsqrt(float v){float result;
    __asm { fld v }
    __asm { fsqrt }
    __asm { fstp result }
    return result;
}
static float hspeed(float x,float z){return hsqrt(x*x+z*z);}
static float clamp01(float v){return v<0.0f?0.0f:(v>1.0f?1.0f:v);}
static float smooth(float t){t=clamp01(t);return t*t*(3.0f-2.0f*t);}
}
namespace PhysicsAccess {
static bool readVelocity(void* physics,float& x,float& y,float& z){
    x=y=z=0.0f;if(!physics)return false;void* vt=field<void*>(physics,0);if(!vt)return false;
    void* getter=field<void*>(vt,0x5c);if(getter!=engine<void*>(0x6f2880)&&getter!=engine<void*>(0x6eff90))return false;
    if(getter==engine<void*>(0x6eff90)){void* owner=field<void*>(physics,0x10);if(owner&&field<u32>(owner,0x28)!=0)return false;}
    x=field<float>(physics,0x20);y=field<float>(physics,0x24);z=field<float>(physics,0x28);return true;
}
static bool swim(void* actor,void* response){return (actor&&field<u8>(actor,0x2d4))||(response&&field<u8>(response,0xfb));}
static bool stableContact(void* response){return response&&field<u8>(response,0xfa)&&field<u8>(response,0xf9);}
}
namespace LocalInfantryAccess {
static bool hasLocalSimulation(){
    void* logic=*engine<void**>(0x99ef80);
    void* server=*engine<void**>(0x99e348);
    return logic&&field<void*>(logic,0)==engine<void*>(0x8aa9e8)&&field<u8>(logic,0x38)&&
        field<u8>(logic,0x3a)&&server&&field<void*>(server,0)==engine<void*>(0x8a9e38)&&
        field<u32>(server,0x100)==2;
}
static bool aliveAndControlled(void* actor){
    void* manager=*engine<void**>(0xa08f60);if(!manager)return false;void* mvt=field<void*>(manager,0);if(!mvt||!field<void*>(mvt,0x30))return false;
    void* player=method<PtrMethod>(manager,0x30)(manager);if(!player)return false;void* pvt=field<void*>(player,0);if(!pvt)return false;
    if(!field<void*>(pvt,0x44)||method<PtrMethod>(player,0x44)(player)!=actor)return false;
    if(!field<void*>(pvt,0x68)||!method<BoolMethod>(player,0x68)(player))return false;
    return true;
}
static void* currentLocalPlayer(){
    void* manager=*engine<void**>(0xa08f60);if(!manager)return 0;
    void* vt=field<void*>(manager,0);if(!vt||!field<void*>(vt,0x30))return 0;
    return method<PtrMethod>(manager,0x30)(manager);
}
}
namespace PlayerFovAccess {
typedef void (__thiscall* NativeSetFov)(void*,float,float);
typedef float (__thiscall* NativeGetFloat)(void*);
static void nativeSetFov(void* player,float target,float duration){
    engine<NativeSetFov>(0x4fa300)(player,target,duration);
}
static float resolveNativeFov(void* player,float target){
    if(!(target==target)||!player)return target;
    if(target!=0.0f)return target;
    void* pvt=field<void*>(player,0);if(!pvt||!field<void*>(pvt,0x17c))return target;
    void* view=method<PtrMethod>(player,0x17c)(player);if(!view)return target;
    void* vvt=field<void*>(view,0);if(!vvt||!field<void*>(vvt,0x58))return target;
    return method<NativeGetFloat>(view,0x58)(view);
}
static bool validPlayerFovPath(void* player){
    if(!player)return false;void* vt=field<void*>(player,0);if(!vt)return false;
    return field<void*>(vt,0x8c)==engine<void*>(0x4fa3c0)&&
           field<void*>(vt,0x184)==engine<void*>(0x4fa070)&&field<void*>(vt,0x44)!=0;
}
}
namespace MovementParameters {
static float triggerSpeed(){u32 v=RuntimeConfig.sharedTriggerSpeedMilliMps;return (v>=1000&&v<=20000)?(float)v/1000.0f:5.0f;}
}
