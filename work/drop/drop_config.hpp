#pragma once
// Reference ABI only. The product host must map these settings into its
// versioned RuntimeConfig/catalog/recovery schema rather than copy offsets.
struct EquipmentDropConfig {
    uint32_t enabled;
    uint32_t physicsDurationMs;
    uint32_t modelDurationMs;
};
static_assert(sizeof(EquipmentDropConfig)==12,"drop reference configuration ABI");
#ifdef INTEGRATED_DROP
#include "runtime_adapter.generated.hpp"
extern "C" volatile EquipmentDropConfig* IntegratedDropConfig=0;
#else
extern "C" volatile EquipmentDropConfig RealEquipmentDropConfig={1,2500,20000};
#endif
struct EquipmentDropMotionConfig {uint32_t massMilli,upMilli,sideMilli,spinGainMilli,motionEnabled;};
#ifdef INTEGRATED_DROP
extern "C" volatile EquipmentDropMotionConfig* IntegratedDropMotionConfig=0;
#else
static volatile EquipmentDropMotionConfig DropMotionConfig={10000,3500,1500,6000,1};
#endif
extern "C" __declspec(dllexport) bool DropConfigGuard(){
#ifdef INTEGRATED_DROP
 if(!IntegratedDropConfig||!IntegratedDropMotionConfig)return false;
 volatile uint32_t* header=(volatile uint32_t*)((volatile unsigned char*)IntegratedDropConfig-DropConfigOffset);
 return header[0]==0x32434642u&&header[1]==DropExpectedConfigVersion&&(volatile unsigned char*)IntegratedDropMotionConfig==(volatile unsigned char*)header+DropMotionOffset;
#else
 return true;
#endif
}
static bool ReadDropMotion(EquipmentDropMotionConfig& s){
#ifdef INTEGRATED_DROP
 volatile EquipmentDropMotionConfig* c=IntegratedDropMotionConfig;
#else
 volatile EquipmentDropMotionConfig* c=&DropMotionConfig;
#endif
 if(!c||!DropConfigGuard())return false;s.massMilli=c->massMilli;s.upMilli=c->upMilli;s.sideMilli=c->sideMilli;s.spinGainMilli=c->spinGainMilli;s.motionEnabled=c->motionEnabled;
 return s.massMilli>=1000&&s.massMilli<=30000&&s.upMilli<=6000&&s.sideMilli<=2000&&s.spinGainMilli>=1000&&s.spinGainMilli<=6000&&s.motionEnabled<=1;
}
static bool ReadDropConfiguration(uint32_t& physicsMs,uint32_t& modelMs){
#ifdef INTEGRATED_DROP
    volatile EquipmentDropConfig* config=IntegratedDropConfig;
    if(!config){physicsMs=modelMs=0;return false;}
#else
    volatile EquipmentDropConfig* config=&RealEquipmentDropConfig;
#endif
    uint32_t enabled=config->enabled;
    physicsMs=config->physicsDurationMs;modelMs=config->modelDurationMs;
    EquipmentDropMotionConfig motion;return ReadDropMotion(motion) && enabled==1 && physicsMs>=100 && physicsMs<=60000 && modelMs>=physicsMs && modelMs<=300000;
}
