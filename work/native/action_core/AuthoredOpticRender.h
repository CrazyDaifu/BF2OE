#pragma once
// The authored clip contains one gun-local rigid delta. Apply it to the
// already evaluated gun so the body, camera, and active action stay native.
static void AuthoredOpticApply(void* skeleton,void* actor,u32 caller){
 if(!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
    !actor||actor!=local_actor()||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||
    !RootSkeletonProfile(skeleton))return;
 void* weapon=inspect_weapon(actor);
 void* comp=weapon?field<void*>(weapon,0x1a4):0;
 void* context=comp&&field<void*>(comp,0)==engine<void*>(0x8f6ca0)?field<void*>(comp,4):0;
 AuthoredOpticFrame selected;
 if(!context||!AuthoredOpticGetFrame(actor,weapon,context,selected)||
    !selected.animation||selected.bone<55||selected.bone>=70||!(selected.phase>=0&&selected.phase<=1))return;
 u32 frames=field<unsigned short>(selected.animation,0x3c);
 if(frames<2||frames>10000)return;
 const float time=selected.phase*(frames-1);
 const u32 frame=(u32)(int)time;
 PoseMatrix optic;
 if(!RootReadAssetFrame(selected.animation,selected.bone,frame,&optic))return;
 if(frame+1<frames){
  PoseMatrix next;
  if(!RootReadAssetFrame(selected.animation,selected.bone,frame+1,&next))return;
  optic=RootArmInterpolate(optic,next,time-frame);
 }
 // A flip owns the attachment in both steady poses. Fade between those
 // endpoints and the moving clip without dropping back to the native bone.
 if(selected.previous&&selected.previousWeight>0.0f){
  const u32 previousFrames=field<unsigned short>(selected.previous,0x3c);
  PoseMatrix previous;
  if(previousFrames>=2&&previousFrames<=10000&&
     RootReadAssetFrame(selected.previous,selected.bone,previousFrames-1,&previous))
   optic=selected.previousWeight>=1.0f?previous:RootArmInterpolate(optic,previous,selected.previousWeight);
 }
 if(selected.endpointWeight>0.0f){
  PoseMatrix endpoint;
  if(RootReadAssetFrame(selected.animation,selected.bone,frames-1,&endpoint))
   optic=RootArmInterpolate(optic,endpoint,selected.endpointWeight);
 }
 u8* pose=field<u8*>(skeleton,4);
 void* definition=field<void*>(skeleton,8);
 if(!pose||!definition)return;
 PoseMatrix gun,raw;
 for(u32 j=0;j<16;++j){gun.a[j]=field<float>(pose,54*72+j*4);raw.a[j]=field<float>(pose,selected.bone*72+j*4);}
 if(PoseRigid(gun))
  DisplayOpticPublish(skeleton,pose,definition,selected.bone,raw,PoseMul(optic,gun));
}
