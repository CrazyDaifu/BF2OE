#pragma once
#include "../../../lens-mvp/source/ads_sight_protocol.hpp"

static void* ads_sight_renderer=nullptr;
static bf2oe_ads_sight::Lookup ads_sight_lookup=nullptr;

extern "C" volatile u32 FarBotCollisionOwnerThread;

static bool RootAdsSightMainThread(){return __readfsdword(0x24)==FarBotCollisionOwnerThread;}

extern "C" void __cdecl BF2OEAdsSightBind(void* renderer,bf2oe_ads_sight::Lookup lookup){
 ads_sight_renderer=lookup?renderer:nullptr;ads_sight_lookup=renderer?lookup:nullptr;
}
static void RootAdsSightObserveZoom(void* complete,u32 previous){
 if(!RootAdsSightMainThread()||field<u32>(complete,0x1c)==previous)return;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):nullptr;
 if(weapon&&field<void*>(complete,0xc)==weapon&&field<void*>(weapon,0x18c)==(u8*)complete+0x10){
  if(ads_sight_lookup&&root_reload.actor==actor&&root_reload.weapon==weapon&&
     root_reload.instance&&!root_reload.exiting){
   root_reload.checkSightDraw=false;
   root_reload.sightProof=field<u32>(complete,0x1c)==1?bf2oe_ads_sight::ResumeRequest:0;
   root_reload.sightStatus=bf2oe_ads_sight::NotChecked;
  }
  AdsPoseReference::stable.count=0;
  if(++AdsPoseReference::aimEpoch==0)++AdsPoseReference::aimEpoch;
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
       (u32)zoom,level,field<u32>(renderer,0x268),AdsPoseReference::aimEpoch,0};
 return true;
}

extern "C" int __cdecl BF2OEAdsSightRead(bf2oe_ads_sight::Owner* view,unsigned drawnRenderer){
 if(!view||view->size!=sizeof(*view)||!drawnRenderer||!RootAdsSightMainThread())return 0;
 void* actor=local_actor();
 void* weapon=actor?inspect_weapon(actor):nullptr;
 if(!weapon||field<u32>(weapon,0x38)!=drawnRenderer)return 0;
 void* ammo=reload_ammo(weapon);
 if(!ammo)return 0;
 const u32 state=field<u32>(ammo,0x3c);
 const bool live=root_reload.segmented?((state>=4&&state<=6)||state==2):state==3;
 if(root_reload.checkSightDraw&&root_reload.actor==actor&&root_reload.weapon==weapon&&
    root_reload.ammo==ammo&&live&&RootAdsSightOwner(actor,weapon,*view)){
  root_reload.checkSightDraw=false;
  return bf2oe_ads_sight::CheckProjection;
 }
 // A staged request can wait longer than the render proof lifetime.
 // Never sample the repeating body's intermediate state as idle.
 if(state!=0){
  if(state!=2||(root_reload.actor==actor&&root_reload.ammo==ammo))return 0;
  void* config=field<void*>(ammo,0x4c);
  if(!config||field<u32>(config,0x3c)!=1)return 0;
 }
 if(!RootAdsSightOwner(actor,weapon,*view))return 0;
 return !playing_reload((void*)view->context);
}

static bool RootAdsSightProof(void* actor,void* weapon,u32& proof,int& status,u32* parts=nullptr){
 using namespace bf2oe_ads_sight;
 Owner view={};
 if(!ads_sight_lookup)status=Unbound;
 else if(!RootAdsSightMainThread())status=WrongThread;
 else if(!RootAdsSightOwner(actor,weapon,view))status=InvalidOwner;
 else status=ads_sight_lookup(&view,&proof);
 if(status!=Fullscreen||!proof||!view.verifiedParts||view.verifiedParts>16)return false;
 if(parts)*parts=view.verifiedParts;
 return true;
}
