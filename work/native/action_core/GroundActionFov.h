#pragma once
#include "NativeIdentityCell.h"
namespace GroundActionFov {
struct State { void* player; float rawTarget; u32 rawWasZero,engaged; NativeIdentityCell actor; };
typedef float (*Boost)(float);
static void reset(State& fov){NativeIdentityClear(fov.actor);fov.player=0;fov.rawTarget=0.0f;fov.rawWasZero=fov.engaged=0;}
static void begin(State& fov,void* actor,Boost boost){
    reset(fov);void* player=LocalInfantryAccess::currentLocalPlayer();
    if(!PlayerFovAccess::validPlayerFovPath(player))return;
    if(method<PtrMethod>(player,0x44)(player)!=actor)return;
    float raw=field<float>(player,0xc0),base=PlayerFovAccess::resolveNativeFov(player,raw);
    if(!(base==base)||base<=0.0f)return;
    if(!NativeIdentityCapture(fov.actor,actor))return;
    fov.player=player;fov.rawTarget=raw;fov.rawWasZero=(raw==0.0f);fov.engaged=1;
    PlayerFovAccess::nativeSetFov(player,boost(base),0.15f);
}
static void restore(State& fov){
    if(!fov.engaged){reset(fov);return;}
    void* player=LocalInfantryAccess::currentLocalPlayer();
    if(player==fov.player&&PlayerFovAccess::validPlayerFovPath(player)&&NativeIdentityLive(fov.actor,fov.actor.object)&&method<PtrMethod>(player,0x44)(player)==fov.actor.object)
        PlayerFovAccess::nativeSetFov(player,fov.rawWasZero?0.0f:fov.rawTarget,0.20f);
    reset(fov);
}
static void output(State& fov,bool active,void* player,float target,float duration,Boost boost){
    if(fov.engaged&&(!NativeIdentityLive(fov.actor,fov.actor.object)||fov.player!=LocalInfantryAccess::currentLocalPlayer()||!PlayerFovAccess::validPlayerFovPath(fov.player)||method<PtrMethod>(fov.player,0x44)(fov.player)!=fov.actor.object))reset(fov);
    if(!active||!fov.engaged||player!=fov.player||player!=LocalInfantryAccess::currentLocalPlayer()){
        PlayerFovAccess::nativeSetFov(player,target,duration);return;
    }
    float base=PlayerFovAccess::resolveNativeFov(player,target);
    if(!(base==base)||base<=0.0f){PlayerFovAccess::nativeSetFov(player,target,duration);return;}
    fov.rawTarget=target;fov.rawWasZero=(target==0.0f);
    PlayerFovAccess::nativeSetFov(player,boost(base),duration);
}
}
