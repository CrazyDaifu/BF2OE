#pragma once
// Borrow the native animation body and replace only the track owned by a
// shared grip or optic. Bundle clocks, transitions and events remain native.
enum McxSideRole {McxAdsRun,McxAdsTransition,McxHipRun,McxHipSprint,McxHipIdle,McxBaseAdsIdle,McxSideRoleCount};
struct McxSideBody {void* bundle;McxSideRole role;};
static const struct {const char* name;McxSideRole role;} mcx_side_body_roles[]={
 {"ac_MCXSE_zoom_run_side",McxAdsRun},
 {"ac_MCXSE_zoom_run_side_base",McxAdsRun},
 {"ac_MCXSE_zoom_run_side_alt",McxAdsRun},
 {"ac_MCXSE_tozoom_side_base",McxAdsTransition},
 {"ac_MCXSE_tozoom_side_alt",McxAdsTransition},
 {"ac_CQ300_run_side_base",McxHipRun},
 {"ac_CQ300_run_side_alt",McxHipRun},
 {"ac_CQ300_sprint_side_base",McxHipSprint},
 {"ac_CQ300_sprint_side_alt",McxHipSprint},
 {"ac_CQ300_stand_side_base",McxHipIdle},
 {"ac_CQ300_stand_side_alt",McxHipIdle},
 {"ac_MCXSE_zoom_stand_side",McxBaseAdsIdle},
 {"ac_MCXSE_zoom_stand_side_base",McxBaseAdsIdle}
};
struct McxSideReference {void* source;WeaponFirePose::View view;};
static struct McxSideBodies {
 void *factory,*sideIdle,*mainIdle;
 u32 generation;
 McxSideBody entries[sizeof(mcx_side_body_roles)/sizeof(mcx_side_body_roles[0])];
 McxSideReference references[McxSideRoleCount];
} mcx_side_bodies={0};

static const McxSideBody* McxSideBodyBinding(void* bundle){
 const WeaponProfileRecord& profile=WeaponProfiles[WeaponProfileIdMcx];
 if(!bundle||profile.status!=1||!profile.issued||!profile.factory||
    mcx_side_bodies.factory!=profile.factory||mcx_side_bodies.generation!=profile.generation)return 0;
 for(const McxSideBody& body:mcx_side_bodies.entries)if(body.bundle==bundle)return &body;
 return 0;
}

static const McxSideBody* McxSideBodyFor(void* instance,void* skeleton){
 if(!instance||display_scope.locked)return 0;
 const WeaponProfileRecord& profile=WeaponProfiles[WeaponProfileIdMcx];
 if(profile.status!=1||!profile.issued||!profile.factory)return 0;
 void* bundle=field<void*>(instance,8);
 const McxSideBody* body=McxSideBodyBinding(bundle);
 if(!bundle||(!body&&mcx_side_bodies.factory==profile.factory&&mcx_side_bodies.generation==profile.generation))return 0;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||field<void*>(actor,0x288)!=skeleton||
    !RootSkeletonProfile(skeleton)||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return 0;
 void* context=field<void*>(ac,4);
 if(WeaponProfileBinding(weapon,context)!=WeaponProfileIdMcx)return 0;
 body=McxSideBodyBinding(bundle);
 return body&&DefaultSideMember(context,instance)?body:0;
}

static u32 McxSideTrackIndex(void* asset,u32 bone){
 if(!WeaponFireAsset(asset)||field<u32>(asset,0x34)<bone)return WeaponFirePose::Bones;
 u32 index=field<const unsigned short*>(asset,0x30)[bone];
 return index<field<u32>(asset,0x28)?index:WeaponFirePose::Bones;
}

static bool McxSideFirstWords(void* asset,short* words){
 u32 root=McxSideTrackIndex(asset,1);
 if(root>=WeaponFirePose::Bones||!field<u8>(asset,0x3f))return false;
 const WeaponFirePose::Track& track=field<const WeaponFirePose::Track*>(asset,0x40)[root];
 if(!track.data)return false;
 for(u32 axis=0;axis<7;axis++){
  const unsigned short* sample=(const unsigned short*)track.data+(axis?track.offset[axis-1]:0);
  u32 head=sample[0],run=head&127;
  if(!run||(head>>8)!=((head&128)?2:run+1))return false;
  words[axis]=(short)sample[1];
 }
 return true;
}

static bool McxSidePoseView(WeaponFirePose::View& view,McxSideRole role,void* asset){
 const bool optic=role==McxBaseAdsIdle;
 u32 index=McxSideTrackIndex(asset,optic?57:1);
 if(index>=WeaponFirePose::Bones)return false;
 const WeaponFirePose::Track* source=field<const WeaponFirePose::Track*>(asset,0x40);
 for(u32 i=0;i<field<u32>(asset,0x28);i++)view.tracks[i]=source[i];
 if(optic){
  void* base=DefaultSideNativeAnimation(mcx_side_bodies.mainIdle);
  u32 other=McxSideTrackIndex(base,57);
  if(other>=WeaponFirePose::Bones||field<unsigned short>(asset,0x3c)!=field<unsigned short>(base,0x3c)||
     field<u8>(asset,0x3f)!=field<u8>(base,0x3f))return false;
  const WeaponFirePose::Track& track=field<const WeaponFirePose::Track*>(base,0x40)[other];
  if(!track.data)return false;
  view.tracks[index]=track;
 }else{
  void* side=DefaultSideNativeAnimation(mcx_side_bodies.sideIdle);
  void* main=DefaultSideNativeAnimation(mcx_side_bodies.mainIdle);
  u32 frames=field<unsigned short>(asset,0x3c),precision=field<u8>(asset,0x3f);
  short sideWords[7],mainWords[7],bodyWords[7];
  if(frames>127||!McxSideFirstWords(side,sideWords)||!McxSideFirstWords(main,mainWords)||!McxSideFirstWords(asset,bodyWords))return false;
  // Move the body by the authored MAIN-to-SIDE offset. This keeps the
  // source pose's translation and uses one editable anchor for both grips.
  u32 scale=(1u<<precision)-1,sideScale=(1u<<field<u8>(side,0x3f))-1,mainScale=(1u<<field<u8>(main,0x3f))-1;
  for(u32 axis=0;axis<7;axis++){
   short value=sideWords[axis];
   if(axis>=4){
    float position=(float)bodyWords[axis]/(float)scale+(float)sideWords[axis]/(float)sideScale-(float)mainWords[axis]/(float)mainScale;
    if(!WeaponFirePose::Quantize(position,scale,value))return false;
   }
   view.samples[index][axis*2]=(unsigned short)(0x0280u|frames);
   view.samples[index][axis*2+1]=(unsigned short)value;
   if(axis)view.tracks[index].offset[axis-1]=(unsigned short)(axis*2);
  }
  view.tracks[index].data=(const unsigned char*)view.samples[index];
 }
 for(u32 i=0;i<20;i++)view.asset[i]=field<u32>(asset,i*4);
 // The former SIDE idle set length explicitly; use its setter's reciprocal
 // of float length, instead of the BAF loader's pre-rounded reciprocal.
 if(role==McxHipIdle)((float*)view.asset)[3]=1.0f/field<float>(asset,8);
 ((float*)view.asset)[5]=-2.0f;
 view.asset[0x40/4]=(u32)view.tracks;
 return true;
}

static bool McxSidePrepareReferences(void* factory,u32 generation){
 // The console script may finish before B420 loads the deferred BAFs. Bind
 // after native finalization, and publish an immutable reference per role.
 static volatile long prepareLock=0;
 if(mcx_side_bodies.factory==factory&&mcx_side_bodies.generation==generation)return true;
 if(_InterlockedCompareExchange(&prepareLock,1,0))return false;
 if(mcx_side_bodies.factory==factory&&mcx_side_bodies.generation==generation){
  _InterlockedExchange(&prepareLock,0);return true;
 }
 mcx_side_bodies.factory=0;
 void* bundles=field<void*>(factory,8);
 mcx_side_bodies.sideIdle=aim_mode_named_object(bundles,"ac_MCXSE_zoom_stand_side_alt");
 mcx_side_bodies.mainIdle=aim_mode_named_object(bundles,"zoom_still");
 for(McxSideReference& reference:mcx_side_bodies.references)reference.source=0;
 for(u32 i=0;i<sizeof(mcx_side_body_roles)/sizeof(mcx_side_body_roles[0]);i++){
  const auto& role=mcx_side_body_roles[i];
  void* bundle=aim_mode_named_object(bundles,role.name);
  mcx_side_bodies.entries[i]={bundle,role.role};
  McxSideReference& reference=mcx_side_bodies.references[role.role];
  void* asset=DefaultSideNativeAnimation(bundle);
  if(!reference.source&&McxSidePoseView(reference.view,role.role,asset))reference.source=asset;
 }
 const WeaponProfileRecord& profile=WeaponProfiles[WeaponProfileIdMcx];
 bool current=profile.issued&&profile.status==1&&profile.factory==factory&&profile.generation==generation;
 if(current){mcx_side_bodies.generation=generation;mcx_side_bodies.factory=factory;}
 _InterlockedExchange(&prepareLock,0);
 return current;
}

static void* McxSideReferenceAnimation(void* bundle,void* asset){
 if(!asset)return 0;
 const McxSideBody* body=McxSideBodyBinding(bundle);if(!body)return asset;
 McxSideReference& reference=mcx_side_bodies.references[body->role];
 return reference.source==asset?reference.view.asset:asset;
}

static void McxSideBodyApply(const McxSideBody& body,void* skeleton,u32 before){
 const WeaponProfileRecord& profile=WeaponProfiles[WeaponProfileIdMcx];
 if(profile.status!=1||!profile.issued||profile.generation!=mcx_side_bodies.generation||
    profile.factory!=mcx_side_bodies.factory||display_scope.locked)return;
 u32 after=0;if(!DefaultSideQueueCount(skeleton,after)||after!=before+1)return;
 u8* queue=field<u8*>(skeleton,0x3c)+before*28;
 void* asset=DefaultSideNativeAnimation(body.bundle);
 // A successfully synthesized steady contribution already has its own basis.
 if(!asset||field<void*>(queue,4)!=asset||field<void*>(queue,0x14))return;
 void* effective=McxSideReferenceAnimation(body.bundle,asset);if(effective==asset)return;
 WeaponFirePose::View* view=WeaponFirePose::Acquire(skeleton);if(!view)return;
 // Native sampling mutates header caches. Borrow the immutable track table
 // through this hierarchy using a private header for the accepted queue item.
 for(u32 i=0;i<20;i++)view->asset[i]=field<u32>(effective,i*4);
 *(void**)(queue+4)=view->asset;
}
