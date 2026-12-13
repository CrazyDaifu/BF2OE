#pragma once
// Optional native message-32 capability. Only a mounted, unique, finite
// non-looping bundle qualifies. No names, registration, dispatch, or writes.
static bool BoltShiftBundle(void* bundle){
 if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b))return false;
 float seconds=field<float>(bundle,0x1c);if(!(seconds>.001f&&seconds<=30))return false;
 void* head=field<void*>(bundle,4);u32 count=field<u32>(bundle,8);if(!head||!count||count>16)return false;
 void* node=field<void*>(head,0);
 for(u32 i=0;i<count;i++){
  if(!node||node==head)return false;void* clip=field<void*>(node,12);
  if(!clip||!field<u8>(clip,0))return false;
  node=field<void*>(node,0);
 }
 return node==head;
}
static bool BoltShiftBranch(void* branch,void*& trigger,void*& bundle){
 trigger=bundle=0;if(!branch||field<void*>(branch,0)!=engine<void*>(0x941c60))return false;
 u32 begin=field<u32>(branch,0x18),end=field<u32>(branch,0x1c);
 if(!begin||end<begin||end-begin>128||((begin|end)&3))return false;
 for(u32 p=begin;p<end;p+=4){void* child=*(void**)p;
  if(!child||field<void*>(child,0)!=engine<void*>(0x941408)||field<u32>(child,0x30)!=32)continue;
  if(trigger)return false;
  u32 b=field<u32>(child,8),e=field<u32>(child,12);
  if(!b||e<b||((b|e)&3)||e-b!=4||field<u32>(child,0x18)!=field<u32>(child,0x1c)||!BoltShiftBundle(*(void**)b))return false;
  trigger=child;bundle=*(void**)b;
 }
 return trigger!=0;
}
