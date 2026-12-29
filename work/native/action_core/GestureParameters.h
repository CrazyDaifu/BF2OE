#pragma once
// GSP1 / GSP2: 11 rows in GestureCommandNames order. 12 bytes per row:
// enabled, enter and exit in 10 ms ticks, gait %, fit, reserved, three signed mm values.
struct GestureParameters {
 u32 enter,exit,follow,fit;
 int offset[3];
};
static GestureParameters GestureDefaults(){
 GestureParameters p={RuntimeConfig.radialGestureEnterPercent,RuntimeConfig.radialGestureExitPercent,50,1,
  {(int)RuntimeConfig.radialGestureOffsetXMm,(int)RuntimeConfig.radialGestureOffsetYMm,(int)RuntimeConfig.radialGestureOffsetZMm}};
 if(p.enter>40)p.enter=20;
 if(p.exit>40)p.exit=30;
 return p;
}
// GSP2 appends 102-byte rows: ASCII template length, 95 name bytes,
// three signed little-endian millimetre corrections. No wildcard matching.
static constexpr u32 GestureSettingsLimit=136+256*102;
static bool GestureValidLayout(const u8* bytes,u32 size){
 if(size<136||size>GestureSettingsLimit)return false;
 u32 magic=*(const u32*)bytes;
 return (magic==0x31505347u&&size==136)||(magic==0x32505347u&&(size-136)%102==0);
}
static GestureParameters GestureParseParameters(const u8* bytes,u32 size,u32 command){
 GestureParameters p=GestureDefaults();
 if(command<1||command>11||!GestureValidLayout(bytes,size))return p;
 const u8* row=bytes+4+12*(command-1);
 if(row[0]!=1||row[1]>40||row[2]>40||row[3]>100||row[4]>1||row[5])return p;
 for(u32 i=0;i<3;i++){
  int value=*(const short*)(row+6+2*i);
  if(value< -300||value>300)return GestureDefaults();
  p.offset[i]=value;
 }
 p.enter=row[1];p.exit=row[2];p.follow=row[3];p.fit=row[4];
 return p;
}
static u8 GestureFold(u8 c){return c>='A'&&c<='Z'?c+32:c;}
static void GestureWeaponOffsets(GestureParameters& p,const u8* bytes,u32 size,const char* name,u32 length){
 if(!name||!length||length>95||!GestureValidLayout(bytes,size))return;
 for(u32 at=136;at<size;at+=102){
  const u8* row=bytes+at;
  if(row[0]!=length)continue;
  u32 i=0;
  while(i<length&&GestureFold(row[1+i])==GestureFold((u8)name[i]))++i;
  if(i!=length)continue;
  const short* offsets=(const short*)(row+96);
  for(i=0;i<3;i++)if(offsets[i]<-300||offsets[i]>300)return;
  for(i=0;i<3;i++){
   int total=p.offset[i]+offsets[i];
   p.offset[i]=total< -300?-300:total>300?300:total;
  }
  return;
 }
}
static GestureParameters GestureReadParameters(u32 command,void* weapon){
 static u8 bytes[GestureSettingsLimit+1];
 static GestureFileStamp previous;
 static bool cached;
 static u32 size;
 OwnedResourcePath::Wide path[OwnedResourcePath::WideCapacity];
 if(!OwnedResourcePath::gameFile(path,"BF2OE\\resources\\","GestureParameters.bin"))return GestureDefaults();
 void* file=OwnedResourcePath::openRead(path);
 if(!file){cached=false;return GestureDefaults();}
 GestureFileStamp stamp;
 bool known=GestureStamp(file,stamp);
 if(!known||!cached||!GestureSameStamp(previous,stamp)){
  typedef int (__stdcall* Read)(void*,void*,u32,u32*,void*);
  size=0;cached=false;
  if(!(*engine<Read*>(0x87f0dc))(file,bytes,sizeof(bytes),&size,0))size=0;
  if(known&&size==stamp.size){previous=stamp;cached=true;}
 }
 GestureClose(file);
 GestureParameters p=GestureParseParameters(bytes,size,command);
 if(size>136){
  u32 length=0;
  const char* name=WeaponProfileTemplateName(weapon,length);
  GestureWeaponOffsets(p,bytes,size,name,length);
 }
 return p;
}
