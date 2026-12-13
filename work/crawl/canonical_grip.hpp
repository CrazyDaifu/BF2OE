// Read the equipped animation system's immutable native still asset, never a live deploy palette.
struct GripCalibrationStats {char magic[8];u32 attempts,ready,denied,lastReason,lastContext,lastClip,lastFrame,lastSource;};
extern "C" __declspec(dllexport) GripCalibrationStats GripCalibrationTelemetry={{'C','R','G','R','P','0','2','0'}};
static bool GripAssetFrame(void* animation,u32 bone,u32 frame,LM& output){
 if(!animation||!Field<unsigned char>(animation,0)||Field<u32>(animation,0x34)>255)return false;
 unsigned short* mapping=Field<unsigned short*>(animation,0x30);u32 count=Field<u32>(animation,0x28);
 if(!mapping||!count||count>256||!Field<unsigned short>(animation,0x3c)||frame>=Field<unsigned short>(animation,0x3c)||!Field<void*>(animation,0x40)||Field<unsigned char>(animation,0x3f)>15)return false;
 // Original7FCD10 missing-track branch7FCFEA returns identity quaternion and zero position.
 if(bone>Field<u32>(animation,0x34)||mapping[bone]==65535){MI(output);return true;}
 if(mapping[bone]>=count)return false;
 LQ q;LV position;typedef void (__thiscall* Sample)(void*,u32,u32,void*);
 ((Sample)0x7ffe50)((unsigned char*)animation+0x3c,mapping[bone],frame,&q);
 ((Sample)0x7ffea0)((unsigned char*)animation+0x3c,mapping[bone],frame,&position);
 float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;if(!(norm>.98f&&norm<1.02f))return false;
 MI(output);((void(__thiscall*)(void*,void*))0x6d9180)(&q,&output);SP(output,position);return MV(output);
}
static void* GripNamedTrigger(void* context,const char* expected){
 void* owner=context?Field<void*>(context,0x48):0;void* system=owner?Field<void*>(owner,4):0;void* sentinel=system?Field<void*>(system,4):0;if(!sentinel)return 0;
 void* todo[64];u32 n=1,visited=0;todo[0]=Field<void*>(sentinel,4);void* found=0;
 while(n&&visited++<512){void* node=todo[--n];if(!node||node==sentinel)continue;
  if(Same((EngineString*)((unsigned char*)node+0xc),expected)){if(found)return 0;found=Field<void*>(node,0x28);}
  if(n>61)return 0;todo[n++]=Field<void*>(node,0);todo[n++]=Field<void*>(node,8);
 }return n?0:found;
}
static void* GripStillClip(void* context){
 const char* names[4]={"still","normal_still","still_stand_t","normal_still_stand_t"};
 for(u32 i=0;i<4;++i){void* trigger=GripNamedTrigger(context,names[i]);if(!trigger)continue;
  u32* begin=Field<u32*>(trigger,8);if(!begin||Field<u32*>(trigger,12)!=begin+1)continue;
  void* bundle=(void*)begin[0];void* head=bundle?Field<void*>(bundle,4):0;if(!head||Field<u32>(bundle,8)!=1)continue;
  void* node=Field<void*>(head,0);if(!node||node==head||Field<void*>(node,0)!=head||Field<void*>(head,4)!=node)continue;
  return Field<void*>(node,0xc);
 }return 0;
}
static bool CalibrateGrip(void* context,LM& grip,LM* fingers){
 ++GripCalibrationTelemetry.attempts;GripCalibrationTelemetry.lastContext=(u32)context;
 void* animation=GripStillClip(context);GripCalibrationTelemetry.lastClip=(u32)animation;GripCalibrationTelemetry.lastReason=1;
 if(!animation){++GripCalibrationTelemetry.denied;return false;}
 // Final still frame agrees with the original P18 stand reference and avoids entry transients.
 u32 frames=Field<unsigned short>(animation,0x3c);if(!frames){++GripCalibrationTelemetry.denied;return false;}
 u32 frame=frames-1;GripCalibrationTelemetry.lastFrame=frame;LM cumulative[55],local;MI(cumulative[0]);GripCalibrationTelemetry.lastReason=2;
 // Only the ancestors of the right wrist and gun are needed; standard70 topology is validated by caller.
 for(u32 bone=1;bone<=54;++bone){bool needed=bone==1||bone>=28;if(!needed)continue;
  if(!GripAssetFrame(animation,bone,frame,local)){++GripCalibrationTelemetry.denied;return false;}
  if(bone>=34&&bone<=53)fingers[bone-34]=local;
  if(bone==1)cumulative[bone]=local;else cumulative[bone]=MM(local,cumulative[(u32)RootParents[bone]]);
 }
 grip=MM(cumulative[54],Inverse(cumulative[33]));if(!MV(grip)){++GripCalibrationTelemetry.denied;return false;}
 ++GripCalibrationTelemetry.ready;GripCalibrationTelemetry.lastReason=0;GripCalibrationTelemetry.lastSource=3;return true;
}
