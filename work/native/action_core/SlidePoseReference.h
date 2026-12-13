#pragma once
// Read-only references for the two admitted resource families. This is not
// mcx_live: enabling slide must not enable manual optics, HUD, input or Play.
static bool DefaultSideSlideAssets(const DefaultSideContract& c){
 if(!c.animation||!c.hipAnimation)return false;
 const u32 bones[3]={0,1,54};
 for(u32 asset=0;asset<2;asset++){
  void* clip=asset?c.animation:c.hipAnimation;u32 tracks=field<u32>(clip,0x28);unsigned short* map=field<unsigned short*>(clip,0x30);
  if(!field<u8>(clip,0)||!map||!tracks||tracks>256)return false;
  u32 frames=field<unsigned short>(clip,0x3c);if(!frames||frames>10000)return false;
  for(u32 k=0;k<3;k++)if(field<u32>(clip,0x34)<bones[k]||map[bones[k]]==65535||map[bones[k]]>=tracks)return false;
 }
 return true;
}
static void* DefaultSideSlideBundle(void* c,u32 slot,u32 variant,const char* native){
 void* original=mcx_named(c,native);if(!original)return 0;
 // Base/off retains the original resource, exactly as the normal Play map.
 // An explicitly configured but unresolved reference must not become a guess.
 int index=WeaponProfileContextIndex(c);if(index<0)return 0;
 const WeaponProfile::Reference& ref=WeaponProfiles[index].profile.actions[slot];
 return ref.mode==WeaponProfile::Explicit&&!WeaponProfile::SharedPose(WeaponProfiles[index].profile,slot)?WeaponProfileBundle(c,slot,variant,native):original;
}
static bool DefaultSideSlideMcxVariant(void* c,u32& variant){
 // A shared playback bundle carries no optic state. Prefer the committed
 // attachment of the live manual owner when that owner is available.
 if(mcx_fov_scope(c)){variant=mcx_variant(c);return true;}
 // The manual state/memory are deliberately cleared when manual aim is off.
 // Prove the currently displayed BASE/ALT from native accepted body instances,
 // rather than treating the absence of that state as an invented BASE commit.
 static const char* const baseNames[]={"still","run","sprint","zoom_still","zoom_run","ac_CQ300_stand_base","ac_CQ300_run_base","ac_CQ300_sprint_base","ac_MCXSE_zoom_stand_base","ac_MCXSE_zoom_run_base","ac_MCXSE_zoom_stand_side_base","ac_MCXSE_zoom_run_side_base"};
 static const char* const altNames[]={"ac_CQ300_stand_alt","ac_CQ300_run_alt","ac_CQ300_sprint_alt","ac_MCXSE_zoom_stand_alt","ac_MCXSE_zoom_run_alt","ac_MCXSE_zoom_stand_side_alt","ac_MCXSE_zoom_run_side_alt"};
 void* choices[2][32];u32 counts[2]={0,0};
 for(u32 i=0;i<sizeof(baseNames)/sizeof(baseNames[0]);i++){void* b=mcx_named(c,baseNames[i]);if(b)choices[0][counts[0]++]=b;}
 for(u32 i=0;i<sizeof(altNames)/sizeof(altNames[0]);i++){void* b=mcx_named(c,altNames[i]);if(b)choices[1][counts[1]++]=b;}
 for(u32 v=0;v<2;v++)for(u32 slot=WeaponProfile::IdleHip;slot<=WeaponProfile::FireSide;slot++){
  if(slot==WeaponProfile::FireSide||slot==WeaponProfile::FireHip||slot==WeaponProfile::FireMain)continue; // Shared fire cannot prove an attachment variant.
  const WeaponProfile::Reference& ref=WeaponProfiles[WeaponProfileIdMcx].profile.actions[slot];
  if(WeaponProfile::SharedPose(WeaponProfiles[WeaponProfileIdMcx].profile,slot))continue;
  if(ref.mode==WeaponProfile::Explicit){
   const char* name=WeaponProfile::Select(WeaponProfiles[WeaponProfileIdMcx].profile,slot,v);
   if(name){void* b=mcx_named(c,name);if(!b||counts[v]==32)return false;choices[v][counts[v]++]=b;}
  }
 }
 void* head=field<void*>(c,0x60);u32 count=field<u32>(c,0x64);if(!head||!count||count>256)return false;
 void* node=field<void*>(head,0);u32 observed=0;
 for(u32 i=0;i<count;i++){
  if(!node||node==head)return false;void* inst=field<void*>(node,8);node=field<void*>(node,0);if(!inst)return false;
  float a=field<float>(inst,0x28),b=field<float>(inst,0x24),d=field<float>(inst,0x20);
  if(!(a>=0&&a<=1.01f&&b>=0&&b<=1.01f&&d>=0&&d<=1.01f))return false;
  if(!(a*b*d>0))continue;void* bundle=field<void*>(inst,8);
  for(u32 v=0;v<2;v++)for(u32 k=0;k<counts[v];k++)if(bundle==choices[v][k])observed|=1u<<v;
 }
 if(node!=head||(observed!=1&&observed!=2))return false;variant=observed==2?1:0;return true;
}
static bool DefaultSideSlideContract(void* weapon,DefaultSideContract& out){
 void* a=local_actor();void* ac=weapon?field<void*>(weapon,0x1a4):0;void* c=ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)?field<void*>(ac,4):0;
 if(!a||inspect_weapon(a)!=weapon||!LocalInfantryAccess::aliveAndControlled(a)||!field<u8>(weapon,0x1cc)||field<u32>(a,0x2b8)||!c||!RootSkeletonProfile(field<void*>(a,0x288)))return false;
 int index=WeaponProfileBinding(weapon,c);AimModeContract graph;
 if(index<0||index>=WeaponProfileCount)return false;
 const WeaponProfileRegistration& reg=WeaponProfileRegistrations[index];
 bool mcx=index==WeaponProfileIdMcx&&reg.adapter==WeaponProfileAdapterMcxPrivate;
 bool mk47=index==WeaponProfileIdMk47&&reg.adapter==WeaponProfileAdapterMk47Native;
 if((!mcx&&!mk47)||!aim_mode_contract(weapon,graph)||graph.context!=c)return false;
 void* z=field<void*>(weapon,0x18c);if(!z||field<void*>(z,0)!=engine<void*>(0x8f58f8)||field<u32>(z,0xc)>1)return false;
 bool ads=field<u32>(z,0xc)!=0,side=ads&&(field<u32>(c,8)&16)!=0;u32 variant=0;
 void *transition=0,*base=0;
 if(mcx){
  if(!mcx_template(weapon)||mcx_m3.stage||mcx_deploy_pending(c)||!DefaultSideSlideMcxVariant(c,variant))return false;
  transition=DefaultSideSlideBundle(c,WeaponProfile::MainIn,variant,variant?"ac_MCXSE_tozoom_alt":"ac_aim_enter_normal");
  base=DefaultSideSlideBundle(c,side?WeaponProfile::IdleSide:ads?WeaponProfile::IdleMain:WeaponProfile::IdleHip,variant,
   side?(variant?"ac_MCXSE_zoom_stand_side_alt":"ac_MCXSE_zoom_stand_side_base"):ads?(variant?"ac_MCXSE_zoom_stand_alt":"zoom_still"):(variant?"ac_CQ300_stand_alt":"still"));
 }else if(mk47){
  // Audited MK47 graph: zoom_normal is MAIN, zoom_still is dedicated SIDE.
  // The slide samples MAIN's authored transition, never the SIDE animation.
  transition=DefaultSideSlideBundle(c,WeaponProfile::MainIn,0,"ac_aim_enter_normal");
  base=DefaultSideSlideBundle(c,side?WeaponProfile::IdleSide:ads?WeaponProfile::IdleMain:WeaponProfile::IdleHip,0,side?"zoom_still":ads?"zoom_normal_still":"still");
 }
 void* aim=DefaultSideAnimation(transition);void* hip=DefaultSideAnimation(base);
 if(!aim||!hip||field<u8>(aim,1)||field<u8>(transition,0x29)||field<u8>(transition,0x2b))return false;
 void* rec=field<void*>(field<void*>(transition,4),0);float length=field<float>(aim,8),duration=field<float>(transition,0x1c);
 float delta=duration-length;if(delta<0)delta=-delta;
 if(field<float>(rec,8)!=0||!(length>.001f&&length<=30&&duration>.001f&&duration<=30)||delta>.001f)return false;
 out=DefaultSideContract();out.context=c;out.factory=field<void*>(c,0x48);out.transition=transition;out.animation=aim;out.hipIdle=base;out.hipAnimation=hip;out.duration=duration;out.pose=field<u32>(c,4);
 return DefaultSideSlideAssets(out);
}
