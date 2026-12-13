#pragma once

static bool WeaponRendererCodeMatches(const u8* code,const u8* pattern,u32 count){
 if(!code)return false;
 for(u32 i=0;i<count;i++)if(code[i]!=pattern[i])return false;
 return true;
}

static u32 WeaponFirstPersonPartLimit(void* weapon){
 if(!weapon)return 0;
 // Use the renderer selected by the same IWeaponObject interface as the
 // native first-person submission, including alternate display objects.
 typedef void* (__thiscall* GetObject)(void*);
 void* object=engine<GetObject>(0x4db070)(weapon);
 void* vtable=object?field<void*>(object,0):0;
 GetObject geometry=vtable?field<GetObject>(vtable,0x160):0;
 void* renderer=geometry?geometry(object):0;
 void* rendererTable=renderer?field<void*>(renderer,0):0;
 if(!rendererTable)return 0;

 // The loaded bundled-mesh part setter reads renderer+258, checks the
 // template's loaded byte and bounds the part index by template+120.
 // Validate this layout and the native current-part getter directly. The
 // template limit covers every geometry/LOD, including later view changes.
 static const u8 setPart[]={0x55,0x8b,0xec,0x56,0x8b,0xf1,0x8b,0x86,0x58,0x02,0,0,
  0x80,0x78,0x4c,0,0x74,0x1e,0x57,0x8b,0x7d,0x0c,0x3b,0xb8,0x20,0x01,0,0,0x7d,0x11,0xe8};
 static const u8 getParts[]={0x8b,0x81,0x84,0x02,0,0,0x85,0xc0,0x75,0x01,0xc3,0x8b,0,0xc3};
 if(!WeaponRendererCodeMatches(field<const u8*>(rendererTable,0x4c),setPart,sizeof(setPart))||
    !WeaponRendererCodeMatches(field<const u8*>(rendererTable,0x5c),getParts,sizeof(getParts)))return 0;
 void* mesh=field<void*>(renderer,0x258);
 if(!mesh||!field<u8>(mesh,0x4c))return 0;
 u32 limit=field<u32>(mesh,0x120);
 return limit&&limit<=16?limit:0;
}

static bool WeaponEmptyRotationTrack(void* asset,u32 trackIndex){
 // Callers have already validated the live BAF header and track index.
 const WeaponFirePose::Track& track=field<const WeaponFirePose::Track*>(asset,0x40)[trackIndex];
 if(!track.data)return false;
 const auto* words=(const unsigned short*)track.data;
 const u32 frames=field<unsigned short>(asset,0x3c);
 u32 begin=0;
 for(u32 axis=0;axis<4;axis++){
  const u32 end=track.offset[axis];
  if(end<=begin||end-begin>2*frames)return false;
  u32 cursor=begin,covered=0;
  while(cursor<end){
   const u32 header=words[cursor],run=header&127;
   const u32 size=(header&128)?2:run+1;
   if(!run||run>frames-covered||header>>8!=size||size>end-cursor)return false;
   for(u32 n=1;n<size;n++)if(words[cursor+n])return false;
   covered+=run;cursor+=size;
  }
  if(covered!=frames)return false;
  begin=end;
 }
 return true;
}
