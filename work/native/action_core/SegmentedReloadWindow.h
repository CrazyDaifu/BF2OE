#pragma once
// A timed intro, repeating middle and outro can share one native bundle.
// Collect the offsets in time order; the native list need not be sorted.
struct RootSegmentWindow {float begin,end;};
static bool RootReadSegmentWindow(void* bundle,RootSegmentWindow& window){
 if(!bundle||field<u32>(bundle,8)!=3)return false;
 void* head=field<void*>(bundle,4);
 if(!head)return false;
 void* prev=head;
 float at[3],length[3];
 for(u32 i=0;i<3;++i){
  void* node=field<void*>(prev,0);
  if(!node||node==head||field<void*>(node,4)!=prev)return false;
  void* clip=field<void*>(node,12);
  if(!clip||!field<u8>(clip,0)||!field<void*>(clip,0x40)||!field<unsigned short>(clip,0x3c))return false;
  float start=field<float>(node,8),seconds=field<float>(clip,8);
  if(!(start>=0&&start<60&&seconds>0&&seconds<=60))return false;
  u32 j=i;
  while(j&&at[j-1]>start){at[j]=at[j-1];length[j]=length[j-1];--j;}
  at[j]=start;length[j]=seconds;prev=node;
 }
 if(field<void*>(prev,0)!=head||field<void*>(head,4)!=prev)return false;
 const float duration=field<float>(bundle,0x1c);
 const float middleEnd=at[1]+length[1],finish=at[2]+length[2];
 // Permit short boundary blends only. Keep independent interiors and never
 // extend the loop beyond the authored outro start.
 if(!(at[0]==0&&at[1]>0&&at[2]>at[1]&&length[1]>=.1f&&
      finish>=duration-.001f&&finish<=duration+.001f))return false;
 for(u32 i=0;i<2;++i){
  const float overlap=at[i]+length[i]-at[i+1];
  if(overlap>.001f&&(overlap>.1f||overlap*8>length[i]||overlap*8>length[i+1]))return false;
 }
 window={at[1],middleEnd>at[2]+.001f?at[2]:middleEnd};return true;
}
static bool RootSegmentWrap(const RootSegmentWindow& w,u32 state,float previous,float current){
 if(!(w.begin>0&&w.end>w.begin)||(state!=5&&state!=2))return false;
 // A real loop crosses both boundaries in the same retained instance.
 const float margin=(w.end-w.begin)*.25f;
 const float tolerance=margin<.2f?margin:.2f;
 return previous>=w.end-tolerance&&previous<=w.end+tolerance&&
        current>=w.begin-.001f&&current<=w.begin+tolerance;
}
