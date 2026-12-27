#pragma once
// BAF v4: bounded variable tracks/frames, left-slot mapping, no engine allocations.
struct GestureBafTrack{unsigned short offset[6];const u8* data;};
struct GestureBafData{unsigned short frames;u8 reserved,precision;GestureBafTrack* tracks;};
// Tracks point into this slot's own bytes. Never copy or move a decoded slot.
struct GestureClip {
 u32 id;
 u8 buffer[80000];
 GestureBafTrack gesture_baf_tracks[128];
 unsigned short gesture_baf_slots[128];
 short gesture_baf_left[26];
 GestureBafData gesture_baf_data;
 bool GestureBafPresent(u32 bone){return bone<26&&gesture_baf_data.tracks&&gesture_baf_left[bone]>=0;}
 bool GestureBafSampleTrack(u32 track,u32 frame,PoseMatrix* out){
  if(!out||frame>=gesture_baf_data.frames||!gesture_baf_data.tracks)return false;
  PoseQuat q;float pos[3];typedef void (__thiscall* Sample)(void*,u32,u32,void*);
  engine<Sample>(0x7ffe50)(&gesture_baf_data,track,frame,&q);
  engine<Sample>(0x7ffea0)(&gesture_baf_data,track,frame,pos);
  float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;if(!(norm>.98f&&norm<1.02f))return false;
  PoseMatrix m=PoseIdentity();q=PoseUnit(q);typedef void (__thiscall* Matrix)(void*,void*);
  engine<Matrix>(0x6d9180)(&q,&m);for(u32 j=0;j<3;j++){if(!(pos[j]==pos[j])||pos[j]>10||pos[j]<-10)return false;m.a[12+j]=pos[j];}
  if(!PoseRigid(m))return false;*out=m;return true;
 }
 bool GestureBafSample(u32 bone,u32 frame,PoseMatrix* out){return GestureBafPresent(bone)&&GestureBafSampleTrack((u32)gesture_baf_left[bone],frame,out);}
 bool GestureBafDecode(const u8* raw,u32 bytes){
  gesture_baf_data.frames=0;gesture_baf_data.tracks=0;for(u32 b=0;b<26;b++)gesture_baf_left[b]=-1;
  if(!raw||bytes<13||bytes>80000||*(const u32*)raw!=4)return false;
  u32 count=*(const unsigned short*)(raw+4);if(!count||count>128)return false;
  u32 header=6+count*2;if(header+5>bytes)return false;u32 found=0;
  for(u32 i=0;i<count;i++){
   u32 boneId=*(const unsigned short*)(raw+6+i*2);gesture_baf_slots[i]=(unsigned short)boneId;
   for(u32 j=0;j<i;j++)if(gesture_baf_slots[j]==boneId)return false;
   if(boneId>=2&&boneId<=27){gesture_baf_left[boneId-2]=(short)i;++found;}
  }
  u32 frames=*(const u32*)(raw+header);if(!found||!frames||frames>1024||raw[header+4]<1||raw[header+4]>15)return false;
  u32 cursor=header+5;
  for(u32 track=0;track<count;track++){
   if(cursor>bytes||2>bytes-cursor)return false;u32 declared=*(const unsigned short*)(raw+cursor),total=0;cursor+=2;
   const u8* first=0;
   for(u32 comp=0;comp<7;comp++){
    if(cursor>bytes||2>bytes-cursor)return false;u32 left=*(const unsigned short*)(raw+cursor);cursor+=2;
    if(!left||left>4096)return false;total+=left;const u8* start=raw+cursor;if(!first)first=start;
    if(comp){u32 offset=(u32)(start-first);if((offset&1)||offset/2>65535)return false;gesture_baf_tracks[track].offset[comp-1]=(unsigned short)(offset/2);}
    u32 covered=0;
    while(left){
     if(cursor>bytes||2>bytes-cursor)return false;u32 head=raw[cursor],skip=raw[cursor+1],n=head&127;
     if(!n||covered+n>frames||skip!=(head&128?2:n+1)||skip>left||skip>(bytes-cursor)/2)return false;
     covered+=n;cursor+=skip*2;left-=skip;
    }if(covered!=frames)return false;
   }if(total!=declared)return false;gesture_baf_tracks[track].data=first;
  }
  if(cursor!=bytes)return false;gesture_baf_data.frames=(unsigned short)frames;gesture_baf_data.reserved=0;gesture_baf_data.precision=raw[header+4];gesture_baf_data.tracks=gesture_baf_tracks;
  // Validate only driven poses; ignored tracks still undergo full structural checks.
  for(u32 f=0;f<frames;f++)for(u32 b=0;b<26;b++)if(GestureBafPresent(b)){PoseMatrix pose;if(!GestureBafSample(b,f,&pose)){gesture_baf_data.frames=0;gesture_baf_data.tracks=0;return false;}}
  return true;
 }
};
