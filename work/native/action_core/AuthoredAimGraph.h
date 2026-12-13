#pragma once
#include "AuthoredSideProfile.h"

struct AuthoredAimPlayback {
 void *nativeTransition,*idleTrigger,*nativeIdle,*sideIdle;
 WeaponProfile::ActionPlayback playback[WeaponProfile::AuthoredSideCount];
};
struct AimModeContract {
 void *context,*modeTrigger,*rootTrigger,*enterNormal,*enterSide,*transition;
 u32 rootBundleSlot,transitionBegin,transitionEnd;
 AuthoredAimPlayback authored;
};

static bool NativeAimSwitch(void* trigger,u32 message){
 return trigger&&field<void*>(trigger,0)==engine<void*>(0x941610)&&field<u32>(trigger,0x30)==message;
}
static void** AuthoredAimPair(void* trigger,u32 message){
 if(!NativeAimSwitch(trigger,message))return 0;
 u32 start=field<u32>(trigger,0x18),end=field<u32>(trigger,0x1c);
 return start&&end>start&&end-start==8&&!(start&3)?(void**)start:0;
}
static void* NativeAimRoot(void* context){
 void* factory=context?field<void*>(context,0x48):0;
 return factory&&field<void*>(factory,0)==engine<void*>(0x940c74)?
        aim_mode_named_object(field<void*>(factory,4),"root"):0;
}
// The native Switch uses child 0 for ADS and child 1 for HIP when present.
static void* NativeAimMountedBranch(void* root,bool ads){
 if(!NativeAimSwitch(root,4))return 0;
 const u32 begin=field<u32>(root,0x18),end=field<u32>(root,0x1c);
 if(!begin||end<=begin||((begin|end)&3))return 0;
 void* branch=((void**)begin)[!ads&&end-begin>=8?1:0];
 return branch!=root?branch:0;
}
static void* AuthoredAimSingleBundle(void* trigger){
 u32 start=field<u32>(trigger,8),end=field<u32>(trigger,0xc);
 return start&&end>start&&end-start==4&&!(start&3)?*(void**)start:0;
}
static bool AuthoredAimCanReverse(void* bundle){
 return WeaponProfileAimBundleReady(bundle,30)&&!field<u8>(bundle,0x28)&&
        !field<u8>(bundle,0x2c)&&!field<u8>(bundle,0x2d);
}
static void* AuthoredAimBranchIdle(void* branch,void*& trigger){
 trigger=0;
 u32 begin=field<u32>(branch,0x18),end=field<u32>(branch,0x1c);
 if(!begin||end<=begin||((begin|end)&3)||end-begin>128)return 0;
 void* found=0;
 for(u32 at=begin;at<end;at+=4){
  void* child=*(void**)at;
  if(!child||field<void*>(child,0)!=engine<void*>(0x941c60)||field<u32>(child,0x18)!=field<u32>(child,0x1c))continue;
  void* bundle=AuthoredAimSingleBundle(child);
  if(!bundle||!field<u8>(bundle,0x2b))continue;
  if(found&&trigger!=child){trigger=0;return 0;} // Distinct idle carriers are ambiguous.
  trigger=child;found=bundle;
 }
 return found;
}
static bool AuthoredAimIdle(void* side,void* replacement,AuthoredAimPlayback& play){
 void* record=McxSharedClipRecord(replacement);
 if(!record||!field<void*>(record,0xc)||!field<u8>(replacement,0x2b)||field<u8>(replacement,0x29))return false;
 float length=field<float>(replacement,0x1c);
 if(!(length>0&&length<=60))return false;
 play.nativeIdle=AuthoredAimBranchIdle(side,play.idleTrigger);
 if(!play.nativeIdle||field<void*>(play.nativeIdle,0)!=field<void*>(replacement,0))return false;
 play.sideIdle=replacement;
 return true;
}

struct AuthoredAimBranches {void *factory,*root,*mode,*main,*side;};
static bool AuthoredAimReadBranches(void* context,AuthoredAimBranches& graph){
 graph={};
 if(!context)return false;
 void* factory=field<void*>(context,0x48);
 if(!factory||field<void*>(factory,0)!=engine<void*>(0x940c74))return false;
 graph.factory=factory;
 void* root=NativeAimRoot(context);
 void** rootChildren=AuthoredAimPair(root,4);
 if(!rootChildren)return false;
 void* mode=rootChildren[0];
 if(!NativeAimSwitch(mode,16))return false;
 graph.mode=mode;
 if(!rootChildren[1]||rootChildren[1]==root||mode==rootChildren[1])return false;
 void** branches=AuthoredAimPair(mode,16);
 if(!branches||!branches[0]||!branches[1]||branches[0]==branches[1]||
    branches[0]==root||branches[1]==root||branches[0]==mode||branches[1]==mode||
    branches[0]==rootChildren[1]||branches[1]==rootChildren[1])return false;
 graph={factory,root,mode,branches[1],branches[0]};
 return true;
}
// A recognized dual graph does not fall back to a name that may belong to the other sight.
static bool AuthoredAimIdleReference(void* context,bool side,void*& bundle){
 bundle=0;
 AuthoredAimBranches graph;
 if(!AuthoredAimReadBranches(context,graph))return graph.mode!=0;
 void* trigger=0;
 bundle=AuthoredAimBranchIdle(side?graph.side:graph.main,trigger);
 return true;
}

// Only the optional native side-entry fallback uses a conventional name.
static bool AuthoredAimGraph(void* context,const WeaponProfile::AuthoredSide& profile,AimModeContract& out){
 out={};
 AuthoredAimBranches graph;
 if(profile.Empty()||!AuthoredAimReadBranches(context,graph))return false;
 void* bundles=field<void*>(graph.factory,8);
 void* normal=AuthoredAimSingleBundle(graph.root);
 void* nativeTransition=AuthoredAimSingleBundle(graph.mode);
 const char* entryName=profile.names[WeaponProfile::AuthoredSideIn];
 const char* transitionName=profile.names[WeaponProfile::AuthoredSideTransition];
 const char* idleName=profile.names[WeaponProfile::AuthoredSideIdle];
 void* side=aim_mode_named_object(bundles,*entryName?entryName:"ac_aim_enter_side");
 void* transition=*transitionName?aim_mode_named_object(bundles,transitionName):nativeTransition;
 if(!AuthoredAimCanReverse(normal)||!AuthoredAimCanReverse(side)||!AuthoredAimCanReverse(nativeTransition)||
    !AuthoredAimCanReverse(transition)||field<void*>(normal,0)!=field<void*>(side,0)||
    field<void*>(nativeTransition,0)!=field<void*>(transition,0))return false;
 AuthoredAimPlayback play={nativeTransition,0,0,0};
 if(*idleName&&!AuthoredAimIdle(graph.side,aim_mode_named_object(bundles,idleName),play))return false;
 for(u32 i=0;i<WeaponProfile::AuthoredSideCount;++i)play.playback[i]=profile.playback[i];
 out={context,graph.mode,graph.root,normal,side,transition,0,0,0,play};
 return true;
}

// SwitchMessageTrigger requests its native bundle after committing the mask.
// Change only that Play call and leave the factory shared by other weapons intact.
static void* AuthoredAimPlay(const AimModeContract& route,void* trigger,void* bundle,
                            u32 mask,u32 previous,u32 priority,float start,float speed,
                            WeaponProfile::ActionPlayback* playback=nullptr){
 if(!route.authored.nativeTransition)return bundle;
 if(route.authored.sideIdle&&trigger==route.authored.idleTrigger&&bundle==route.authored.nativeIdle&&
     (mask&20)==20&&speed>0){
  if(playback)*playback=route.authored.playback[WeaponProfile::AuthoredSideIdle];
  return route.authored.sideIdle;
 }
 if(priority!=10000||start!=1.0f||(speed!=1.0f&&speed!=-1.0f))return bundle;
 if(trigger==route.rootTrigger&&bundle==route.enterNormal&&((mask^previous)&4)&&
     ((mask&4)!=0)==(speed>0)&&((speed>0?mask:previous)&16)){
  if(playback){
   *playback=route.authored.playback[WeaponProfile::AuthoredSideIn];
   playback->seconds=field<float>(route.enterNormal,0x1c);
  }
  return route.enterSide;
 }
 if(trigger==route.modeTrigger&&bundle==route.authored.nativeTransition&&(mask&4)&&
     ((mask^previous)&16)&&((mask&16)!=0)==(speed>0)){
  if(playback)*playback=route.authored.playback[WeaponProfile::AuthoredSideTransition];
  return route.transition;
 }
 return bundle;
}
