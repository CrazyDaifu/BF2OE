#pragma once
#include "../../../lens-mvp/source/ads_sight_protocol.hpp"

static void* ads_sight_renderer=nullptr;
static bf2oe_ads_sight::Lookup ads_sight_lookup=nullptr;

extern "C" volatile u32 FarBotCollisionOwnerThread;

static bool RootAdsSightMainThread(){return __readfsdword(0x24)==FarBotCollisionOwnerThread;}

extern "C" void __cdecl BF2OEAdsSightBind(void* renderer,bf2oe_ads_sight::Lookup lookup){
 ads_sight_renderer=lookup?renderer:nullptr;ads_sight_lookup=renderer?lookup:nullptr;
}
static bool RootSightRetryable(int status){
 using namespace bf2oe_ads_sight;
 return status==Busy||status==NoDraw||status==StaleDraw||status==ProbePending||
        status==GeometryUnavailable||status==NoRevision||status==Unresolved||
        status==ChangedView||status==InvalidOwner;
}
template<class Action> static void RootSightEdge(Action& action,u32 level){
 action.sightSince=clock_ms();
 action.sightPending=level==1;
 action.sightProof=level==1?bf2oe_ads_sight::ResumeRequest:0;
 action.sightStatus=bf2oe_ads_sight::NotChecked;
}
static void RootBoltSightZoom(void* actor,void* weapon,u32 level);
static void RootAdsSightObserveZoom(void* complete,u32 previous){
 if(!RootAdsSightMainThread()||field<u32>(complete,0x1c)==previous)return;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):nullptr;
 if(weapon&&field<void*>(complete,0xc)==weapon&&field<void*>(weapon,0x18c)==(u8*)complete+0x10){
  if(ads_sight_lookup)RootBoltSightZoom(actor,weapon,field<u32>(complete,0x1c));
  if(ads_sight_lookup&&root_reload.actor==actor&&root_reload.weapon==weapon&&
     root_reload.instance&&!root_reload.exiting){
   RootSightEdge(root_reload,field<u32>(complete,0x1c));
  }
  AdsPoseReference::stable.count=0;
  if(++AdsPoseReference::aimEpoch==0)++AdsPoseReference::aimEpoch;
 }
}

static bool RootAdsSightOwner(void* actor,void* weapon,bf2oe_ads_sight::Owner& view){
 if(!ads_sight_renderer||!AdsReloadEnabledFor(weapon)||!ActionCoreFrame.facts.actorEpoch||
    ActionCoreFrame.facts.actor!=(u32)actor||!ActionCoreFrame.facts.weaponEpoch||
    ActionCoreFrame.facts.weapon!=(u32)weapon)return false;
 void *zoom=nullptr,*selected=nullptr,*renderer=nullptr;
 if(!SideZoomLodDisplayedOwner(actor,zoom,selected,renderer)||selected!=weapon||
    field<void*>(renderer,0)!=(const u8*)ads_sight_renderer+0x21b350||
    field<void*>(renderer,0x2ac)!=weapon||field<u32>(renderer,0x28c)!=0||
    !field<void*>(renderer,0x284))return false;
 const u32 level=field<u32>(zoom,0xc);
 if(level!=1||field<u8>(zoom,0x14)||field<u8>(zoom,0x16)||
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
       (u32)zoom,level,field<u32>(renderer,0x268),AdsPoseReference::aimEpoch,
       ActionCoreFrame.facts.weaponEpoch,field<u32>(context,4),0,{},0};
 const auto& cache=root_cache;
 if(cache.valid&&cache.sightIdle&&cache.actor==actor&&cache.weapon==weapon&&cache.context==context&&
    cache.sightStance==view.stance&&cache.sightBranch==view.branch&&cache.sightActorEpoch==view.actorEpoch&&
    cache.sightWeaponEpoch==view.weaponEpoch&&cache.skeleton&&field<void*>(actor,0x288)==cache.skeleton&&
    field<void*>(cache.skeleton,4)==cache.pose&&field<void*>(cache.skeleton,8)==cache.definition){
  view.idleBundle=(u32)cache.sightIdle;
  for(u32 i=0;i<4;++i)for(u32 j=0;j<3;++j)view.idleBasis[i][j]=cache.relative.a[i*4+j];
 }
 return true;
}

// Verify one fully weighted idle member. No graph traversal or live pose
// read is needed for a one-part sight with its own cached reference.
static bool RootSightIdleDraw(void* context,void* idle){
 if(!idle||field<u32>(context,0x64)!=1||(field<u32>(context,8)&~16u)!=4)return false;
 void* head=field<void*>(context,0x60);
 void* node=head?field<void*>(head,0):nullptr;
 if(!node||node==head||field<void*>(node,0)!=head)return false;
 void* member=field<void*>(node,8);
 if(!member||field<void*>(member,8)!=idle)return false;
 const float weight=field<float>(member,0x28)*field<float>(member,0x24)*field<float>(member,0x20);
 return weight>=.999f&&weight<=1.01f;
}

extern "C" int __cdecl BF2OEAdsSightRead(bf2oe_ads_sight::Owner* view,unsigned drawnRenderer){
 using namespace bf2oe_ads_sight;
 if(!view||view->size!=sizeof(*view)||!drawnRenderer||!RootAdsSightMainThread())return 0;
 void* actor=local_actor();
 void* weapon=actor?inspect_weapon(actor):nullptr;
 if(!weapon||field<u32>(weapon,0x38)!=drawnRenderer)return 0;
 void* ammo=reload_ammo(weapon);
 if(!ammo||!RootAdsSightOwner(actor,weapon,*view))return 0;
 if(!view->idleBundle||field<u32>(ammo,0x3c))return CheckProjection;
 if(view->lod&&field<u32>((void*)drawnRenderer,0x1dc)==1)return CheckProjection;
 return RootSightIdleDraw((void*)view->context,(void*)view->idleBundle)?IdleDraw:CheckProjection;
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
