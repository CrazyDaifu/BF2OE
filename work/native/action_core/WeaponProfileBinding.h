#pragma once
#include "WeaponTemplateName.h"
static int WeaponProfileIndex(void* weapon){
 u32 length=0;const char* name=WeaponProfileTemplateName(weapon,length);if(!name)return -1;
 for(u32 index=0;index<WeaponProfileCount;index++){
  const char* wanted=WeaponProfileRegistrations[index].weapon;u32 i=0;
  for(;i<length&&wanted[i]&&WeaponProfile::Fold(name[i])==WeaponProfile::Fold(wanted[i]);++i){}
  if(i==length&&!wanted[i])return (int)index;
 }return -1;
}
// B420 factory-load 7f5ec0 sets manager.current before console script loading;
// context constructor 7f7950 stores that exact factory at context+48.
// Capture at the existing script hook, never infer a receipt on first playback.
static void* WeaponProfileLoadingFactory(){
 void* manager=*engine<void**>(0xa33a98);
 if(!manager||field<void*>(manager,0)!=engine<void*>(0x940de0))return 0;
 void* factory=field<void*>(manager,0x18);
 return factory&&field<void*>(factory,0)==engine<void*>(0x940c74)?factory:0;
}
static bool WeaponProfileComplete(unsigned int index,unsigned int generation,void* factory,unsigned int result){
 if(index>=WeaponProfileCount)return false;
 WeaponProfileRecord& r=WeaponProfiles[index];
 if(r.generation!=generation)return false; // Nested/replaced load is not ours.
 if(!(result&255)||r.status!=1||!factory||WeaponProfileLoadingFactory()!=factory)return WeaponProfileReject(index,40);
 r.factory=factory;r.issued=1;return true;
}
#include "WeaponProfileReferences.h"
#include "WeaponFireTiming.h"
static bool McxSidePrepareReferences(void*,u32);
struct WeaponProfileNativeLookup {
 void* factory;
 bool operator()(bool trigger,const char* name){return aim_mode_named_object(field<void*>(factory,trigger?4:8),name)!=0;}
};
static int WeaponProfileBinding(void* weapon,void* context){
 int index=WeaponProfileIndex(weapon);if(index<0)return -1;
 WeaponProfileRecord& r=WeaponProfiles[index];if(r.status!=1||!r.issued)return -1;
 void* a=local_actor();void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(!a||inspect_weapon(a)!=weapon||!context||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||field<void*>(ac,4)!=context||!r.factory||field<void*>(context,0x48)!=r.factory)return -1;
 if(!r.validated){
  if(index==WeaponProfileIdMcx){
   if(!McxSidePrepareReferences(r.factory,r.generation))return -1;
   McxPrepareActionTiming(r.factory,r.generation);
  }
  WeaponFireInheritRestart(r.factory,index==WeaponProfileIdMcx);
  WeaponProfileNativeLookup lookup={r.factory};u32 slot=0,variant=0;
  // Report the first missing author reference. Consumers resolve their own
  // candidates against the verified graph and can keep a valid alternate.
  if(!WeaponProfile::References(r.profile,lookup,slot,variant)){
   WeaponProfileLocation={3,0,0,0,slot,variant};
   WeaponProfileDebug.index=index;WeaponProfileDebug.generation=r.generation;WeaponProfileDebug.status=r.status;
   WeaponProfileDebug.reason=30;WeaponProfileDebug.lastSlot=slot;++WeaponProfileDebug.rejected;
  }
  r.validated=1;
 }
 return index;
}
static int WeaponProfileContextIndex(void* context){void* a=local_actor();return WeaponProfileBinding(a?inspect_weapon(a):0,context);}
// Only these registered slots have a verified native source supplied by the
// caller. An omitted override uses that source, including the current optic.
static bool WeaponProfileNativeAimSource(int index,u32 slot){
 using namespace WeaponProfile;
 if(index==WeaponProfileIdMcx)return slot==SideIn||slot==MainToSide||slot==OpticHipAlt||slot==OpticHipBase;
 return index==WeaponProfileIdMk47&&(slot==MainIn||slot==SideIn||slot==MainToSide);
}
static void* WeaponProfileBundle(void*,u32,u32,const char*);
static bool WeaponProfileAimBundleReady(void* bundle,float limit){
 void* record=McxSharedClipRecord(bundle);
 if(!record||!field<void*>(record,0xc)||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b))return false;
 float length=field<float>(bundle,0x1c);
 return length>0&&length<limit;
}
static bool WeaponProfileAimEnabled(void* weapon,void* context){
 int index=WeaponProfileBinding(weapon,context);if(index<0)return false;
 const WeaponProfileRegistration& reg=WeaponProfileRegistrations[index];
 bool mcx=index==WeaponProfileIdMcx&&reg.adapter==WeaponProfileAdapterMcxPrivate;
 bool mk47=index==WeaponProfileIdMk47&&reg.adapter==WeaponProfileAdapterMk47Native;
 if(!mcx&&!mk47)return false;
 const WeaponProfile::Profile& p=WeaponProfiles[index].profile;
 if(p.dedicatedAim==WeaponProfile::ToggleOff)return false;
 // MCX's enhanced entry is a Play override. Its original graph still has
 // native entry bundles when an enhanced clip does not qualify.
 if(mk47)return WeaponProfileAimBundleReady(WeaponProfileBundle(context,WeaponProfile::MainIn,0,"ac_aim_enter_normal"),60)&&
  WeaponProfileAimBundleReady(WeaponProfileBundle(context,WeaponProfile::SideIn,0,"ac_aim_enter_side"),60)&&
  WeaponProfileAimBundleReady(WeaponProfileBundle(context,WeaponProfile::MainToSide,0,"ac_aim_transition"),60);
 for(u32 v=0;v<2;v++){
  if(!WeaponProfileAimBundleReady(WeaponProfileBundle(context,WeaponProfile::MainToSide,v,v?"ac_normal_to_side_alt":"ac_normal_to_side_base"),2))return false;
 }
 return true;
}

#include "AuthoredAimGraph.h"
static bool AimModeNativeContract(void* context,int index,AimModeContract& out) {
    out={};
    if(!context||(index!=WeaponProfileIdMcx&&index!=WeaponProfileIdMk47))return false;
    void* owner=field<void*>(context,0x48);if(!owner)return false;
    void* triggerTable=field<void*>(owner,4);
    void* bundleTable=field<void*>(owner,8);
    void* root=aim_mode_named_object(triggerTable,"root");
    if(!root||field<void*>(root,0)!=engine<void*>(0x941610)||field<u32>(root,0x30)!=4)return false;
    u32 nativeChildren=field<u32>(root,0x18),nativeEnd=field<u32>(root,0x1c);
    if(!nativeChildren||nativeEnd-nativeChildren!=8)return false;
    void* mode=*(void**)nativeChildren;
    // The next three names are the audited native graph topology, not a
    // discovery protocol or action fallback. Configured refs resolve at Play.
    void* normal=aim_mode_named_object(bundleTable,"ac_aim_enter_normal");
    void* side=aim_mode_named_object(bundleTable,"ac_aim_enter_side");
    void* transition=aim_mode_named_object(bundleTable,"ac_aim_transition");
    void* hipNode=aim_mode_named_object(triggerTable,"normal");
    void* mainNode=aim_mode_named_object(triggerTable,index==WeaponProfileIdMk47?"zoom_normal":"zoom");
    void* sideNode=aim_mode_named_object(triggerTable,"zoom_side");
    if(!mode||mode!=aim_mode_named_object(triggerTable,"ac_aim_mode")||
       !WeaponProfileAimBundleReady(normal,60)||!WeaponProfileAimBundleReady(side,60)||!WeaponProfileAimBundleReady(transition,60)||
       normal==side||!hipNode||!mainNode||!sideNode||mainNode==sideNode)return false;
    if(field<void*>(mode,0)!=engine<void*>(0x941610)||field<u32>(mode,0x30)!=16)return false;
    u32 mb=field<u32>(mode,0x18),me=field<u32>(mode,0x1c);
    u32 rb=field<u32>(root,0x18),re=field<u32>(root,0x1c);
    if(!mb||me-mb!=8||!rb||re-rb!=8)return false;
    if(((void**)rb)[1]!=hipNode||((void**)mb)[0]!=sideNode||((void**)mb)[1]!=mainNode)return false;
    u32 rootBB=field<u32>(root,8),rootBE=field<u32>(root,0xc);
    if(!rootBB||rootBE-rootBB!=4)return false;
    void* current=*(void**)rootBB;
    if(current!=normal&&current!=side)return false;
    u32 transBB=field<u32>(mode,8),transBE=field<u32>(mode,0xc);
    if(!transBB||(transBE!=transBB&&transBE-transBB!=4)||*(void**)transBB!=transition)return false;
    out.context=context;out.modeTrigger=mode;out.rootTrigger=root;
    out.enterNormal=normal;out.enterSide=side;out.transition=transition;
    out.rootBundleSlot=rootBB;out.transitionBegin=transBB;out.transitionEnd=transBB+4;
    return true;
}
static bool aim_mode_contract(void* weapon,AimModeContract& out) {
    void* comp=weapon?field<void*>(weapon,0x1a4):0;
    void* context=comp&&field<void*>(comp,0)==engine<void*>(0x8f6ca0)?field<void*>(comp,4):0;
    return AimModeNativeContract(context,context?WeaponProfileBinding(weapon,context):-1,out);
}
