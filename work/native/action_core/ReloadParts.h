#pragma once
// Nonzero slots cut from the fixed body in a different model must not
// inherit a cartridge or bolt track from the full model during reload.
namespace ReloadParts {
struct Plan {
 void *member,*idle;
 u32 start,epoch,renderer,mesh,lod,mask,actorEpoch,weaponEpoch;
 GripSpace::Layout storage;
 PoseMatrix anchors[15];
};
static Plan plan={};
static bool fixedPart(void* clip,u32 slot,PoseMatrix& anchor){
 const u32 frames=field<unsigned short>(clip,0x3c);
 if(!frames||frames>10000)return false;
 const u32 at[]={0,frames/2,frames-1};
 for(u32 i=0;i<3;i++){
  if(i&&at[i]==at[i-1])continue;
  PoseMatrix gun,part;
  if(!RootReadAssetFrame(clip,54,at[i],&gun)||!RootReadAssetFrame(clip,slot,at[i],&part)||
     !PoseBaseline::agrees(gun,part))return false;
  if(!i)anchor=PoseMul(part,PoseInv(gun));
 }
 return true;
}
static u32 select(void* actor,void* weapon,void* member,u32 start){
 using namespace bf2oe_ads_sight;
 if(!ads_sight_lookup||!RootAdsSightMainThread()||!root_cache.sightIdle||
    AdsPoseReference::source!=AdsPoseReference::Mounted||root_cache.sightBranch)return 0;
 Owner view={};
 if(!RootAdsSightOwner(actor,weapon,view)||!view.lod||view.branch||!view.idleBundle||
    view.idleBundle!=(u32)root_cache.sightIdle||view.lod!=SideZoomNativeLod((void*)view.zoom))return 0;
 void* idle=RootSingleAnimation(root_cache.sightIdle);
 if(!idle||!field<u8>(idle,0))return 0;
 const auto storage=GripSpace::layout(idle);
 const bool same=plan.member==member&&plan.start==start&&
    plan.actorEpoch==view.actorEpoch&&plan.weaponEpoch==view.weaponEpoch&&
    plan.idle==idle&&plan.epoch==view.aimEpoch&&plan.renderer==view.renderer&&
    plan.mesh==view.meshTemplate&&plan.lod==view.lod&&plan.storage==storage;
 if(same&&!plan.mask)return 0;
 unsigned ticket=0;view.verifiedParts=PartQuery;
 if(ads_sight_lookup(&view,&ticket)!=PartReply||ticket)return 0;
 const u32 count=field<u32>((void*)view.renderer,0x1dc);
 if(count<2||count>16)return 0;
 const u32 mask=view.verifiedParts&((1u<<count)-2u);
 if(same)return mask&plan.mask;
 plan.actorEpoch=view.actorEpoch;plan.weaponEpoch=view.weaponEpoch;
 plan.member=member;plan.start=start;plan.idle=idle;plan.epoch=view.aimEpoch;
 plan.renderer=view.renderer;plan.mesh=view.meshTemplate;plan.lod=view.lod;plan.storage=storage;plan.mask=0;
 for(u32 i=1;i<16;i++)if((mask&(1u<<i))&&fixedPart(idle,54+i,plan.anchors[i-1]))plan.mask|=1u<<i;
 return plan.mask;
}
// Only a substituted shift or a carried cycle can request a model
// remap. Never alter the primary native zoom_shift or a root-only borrow.
static void align(void* actor,void* weapon,void* member,u32 start,PoseMatrix* out,u32 last){
 if(last<=54||last>69)return;
 const u32 mask=select(actor,weapon,member,start);
 for(u32 i=1;mask&&i<=last-54;i++)if(mask&(1u<<i)){
  const auto next=PoseMul(plan.anchors[i-1],out[53]);
  if(PoseRigid(next))out[53+i]=next;
 }
}
static u32 apply(u8* pose,const PoseMatrix& gun,u32 mask,PoseMatrix* saved){
 u32 changed=0;
 for(u32 i=1;i<16&&mask;i++)if(mask&(1u<<i)){
  mask^=1u<<i;
  auto& value=*reinterpret_cast<PoseMatrix*>(pose+(54+i)*72);
  const auto next=PoseMul(plan.anchors[i-1],gun);
  if(!PoseRigid(value)||!PoseRigid(next))continue;
  saved[i-1]=value;value=next;changed|=1u<<i;
 }
 return changed;
}
static void restore(u8* pose,u32 mask,const PoseMatrix* saved){
 for(u32 i=1;i<16&&mask;i++)if(mask&(1u<<i)){
  mask^=1u<<i;*reinterpret_cast<PoseMatrix*>(pose+(54+i)*72)=saved[i-1];
 }
}
}
