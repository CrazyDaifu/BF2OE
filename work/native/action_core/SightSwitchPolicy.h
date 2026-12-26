#pragma once
#include "../../../lens-mvp/source/motion_schedule_protocol.hpp"

// Only a native sight switch can be a presentation-only interruption.
// Equipment, deployment and unrelated high-priority actions never enter here.
namespace SightSwitch {
using Decision=bf2oe_motion_schedule::SwitchDecision;
static void observe(void* context,u32 message,u32 priority,Decision decision,
                    void* trigger,void* bundle,void* instance);
static u32 message(void* trigger,u32 priority){
 if(priority<=9000||!trigger||field<void*>(trigger,0)!=engine<void*>(0x941610))return 0;
 const u32 mask=field<u32>(trigger,0x30);
 return mask==4||mask==16?mask:0;
}
// Filled by the existing entry-barrier walk. Borrowed only for this input.
struct Layers {
 void* shot;
 bool reload;
 void read(void* instance,void* trigger,void* bundle){
  if(!trigger||!bundle||field<void*>(trigger,0)!=engine<void*>(0x941408))return;
  const u32 action=field<u32>(trigger,0x30);
  if(action!=1&&action!=2)return;
  const float t=field<float>(instance,0x10),length=field<float>(bundle,0x1c);
  if(!(t>=0&&t<length))return;
  const bool active=field<float>(instance,0x28)>0;
  if(action==1&&(active||field<u8>(instance,0x34)))shot=instance;
  if(action==2&&active)reload=true;
 }
};
}
