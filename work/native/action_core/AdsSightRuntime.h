#pragma once
#include "../../../lens-mvp/source/ads_sight_protocol.hpp"

static void* ads_sight_renderer=nullptr;
static bf2oe_ads_sight::Lookup ads_sight_lookup=nullptr;
static u32 ads_sight_aim_epoch=1;
extern "C" volatile u32 FarBotCollisionOwnerThread;

static bool RootAdsSightMainThread(){return __readfsdword(0x24)==FarBotCollisionOwnerThread;}

extern "C" void __cdecl BF2OEAdsSightBind(void* renderer,bf2oe_ads_sight::Lookup lookup){
 ads_sight_renderer=lookup?renderer:nullptr;ads_sight_lookup=renderer?lookup:nullptr;
}
static void RootAdsSightObserveZoom(void* complete,u32 previous){
 if(!ads_sight_lookup||!RootAdsSightMainThread()||field<u32>(complete,0x1c)==previous)return;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):nullptr;
 if(weapon&&field<void*>(complete,0xc)==weapon&&field<void*>(weapon,0x18c)==(u8*)complete+0x10){
  if(++ads_sight_aim_epoch==0)++ads_sight_aim_epoch;
 }
}

static bool RootAdsSightOwner(void* actor,void* weapon,bf2oe_ads_sight::Owner& view){
 if(!ads_sight_renderer||!AdsReloadEnabledFor(weapon)||!ActionCoreFrame.facts.actorEpoch||
    ActionCoreFrame.facts.actor!=(u32)actor)return false;
 void *zoom=nullptr,*selected=nullptr,*renderer=nullptr;
 if(!SideZoomLodDisplayedOwner(actor,zoom,selected,renderer)||selected!=weapon||
    field<void*>(renderer,0)!=(const u8*)ads_sight_renderer+0x21b350||
    field<void*>(renderer,0x2ac)!=weapon||field<u32>(renderer,0x28c)!=0||
    !field<void*>(renderer,0x284))return false;
 const u32 level=field<u32>(zoom,0xc);
 if(!level||field<u8>(zoom,0x14)||field<u8>(zoom,0x16)||
    (DefaultSidePresentationOwns()&&
     (!DefaultSidePresentationKeepsScope()||DefaultSidePresentationPhase()!=1)))return false;
 void* ac=field<void*>(weapon,0x1a4);
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return false;
 void* context=field<void*>(ac,4);
 void* definition=field<void*>(renderer,0x258);
 const float fov=field<float>(renderer,0x268);
 if(!context||!definition||!field<u8>(definition,0x4c)||!(fov>.1f&&fov<3.15f))return false;
 const u32 lod=field<u32>(renderer,0x290);
 if(lod>=8)return false;
 view={sizeof(view),(u32)actor,ActionCoreFrame.facts.actorEpoch,(u32)weapon,field<u32>(weapon,0x10),
       (u32)context,(u32)renderer,(u32)definition,lod,field<u32>(context,8)&16u,
       (u32)zoom,level,field<u32>(renderer,0x268),ads_sight_aim_epoch};
 return true;
}

extern "C" int __cdecl BF2OEAdsSightRead(bf2oe_ads_sight::Owner* view,unsigned drawnRenderer){
 if(!view||view->size!=sizeof(*view)||!drawnRenderer||!RootAdsSightMainThread())return 0;
 void* actor=local_actor();
 void* weapon=actor?inspect_weapon(actor):nullptr;
 if(!weapon||field<u32>(weapon,0x38)!=drawnRenderer)return 0;
 void* ammo=reload_ammo(weapon);
 if(!ammo||field<u32>(ammo,0x3c)!=0||!RootAdsSightOwner(actor,weapon,*view))return 0;
 return !playing_reload((void*)view->context);
}

static bool RootAdsSightProof(void* actor,void* weapon,u32& proof,int& status){
 using namespace bf2oe_ads_sight;
 Owner view={};
 if(!ads_sight_lookup)status=Unbound;
 else if(!RootAdsSightMainThread())status=WrongThread;
 else if(!RootAdsSightOwner(actor,weapon,view))status=InvalidOwner;
 else status=ads_sight_lookup(&view,&proof);
 return status==Fullscreen&&proof;
}
