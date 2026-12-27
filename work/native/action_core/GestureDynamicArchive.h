#pragma once
// Registered names are fixed; archive contents/offsets/hashes are discovered.
extern "C" void* __cdecl memset(void*,int,unsigned int);
#pragma function(memset)
extern "C" void* __cdecl memset(void* p,int c,unsigned int n){volatile u8* b=(volatile u8*)p;for(u32 i=0;i<n;i++)b[i]=(u8)c;return p;}
#include "GestureInflater.h"
#include "../owned_resource_path.hpp"
struct GesturePool {u32 count,assets[9];};
static GesturePool GesturePools[11];
struct GestureDynamicEntry {u32 offset,packed,unpacked,crc,method,flags,present;bool shortIncompatible;};
static GestureDynamicEntry gesture_entries[99];
static u32 gesture_archive_bytes,gesture_central_start;
static u8 gesture_zip_tail[65557],gesture_packed[80000];
// ZIP's own integrity check; no publisher hash whitelist. Two nibble steps/byte.
static u32 GestureCRC(const u8* p,u32 n){
 static const u32 table[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
 u32 c=0xffffffffu;for(u32 i=0;i<n;i++){c^=p[i];c=(c>>4)^table[c&15];c=(c>>4)^table[c&15];}return c^0xffffffffu;
}
static bool gesture_io_failed;
static bool GestureReadAt(void* file,u32 offset,u8* out,u32 bytes){
 typedef u32 (__stdcall* Seek)(void*,long,long*,u32);typedef int (__stdcall* Read)(void*,void*,u32,u32*,void*);
 if(offset>gesture_archive_bytes||bytes>gesture_archive_bytes-offset)return false;
 if((*engine<Seek*>(0x87f194))(file,(long)offset,0,0)!=offset){gesture_io_failed=true;return false;}
 u32 got=0;
 if(!(*engine<Read*>(0x87f0dc))(file,out,bytes,&got,0)||got!=bytes){gesture_io_failed=true;return false;}
 return true;
}
static void* GestureOpen(){
 OwnedResourcePath::Wide path[OwnedResourcePath::WideCapacity];
 if(!OwnedResourcePath::gameFile(path,"BF2OE\\resources\\",GestureArchiveName))return nullptr;
 typedef u32 (__stdcall* Size)(void*,u32*);
 void* file=OwnedResourcePath::openRead(path);if(!file)return nullptr;
 gesture_archive_bytes=(*engine<Size*>(0x87f198))(file,0);return file;
}
static void GestureClose(void* file){typedef int (__stdcall* Close)(void*);(*engine<Close*>(0x87f15c))(file);}
static u32 GestureRegisteredName(const u8* name,u32 len){
 const char prefix[]="gestures/";if(len<15||len>128)return 0;for(u32 i=0;i<9;i++)if(name[i]!=(u8)prefix[i])return 0;
 for(u32 command=0;command<11;command++){
  const char* key=GestureCommandNames[command];u32 n=0;while(key[n])++n;
  if(len!=9+n+5)continue;
  u32 i=0;for(;i<n;i++)if(name[9+i]!=(u8)key[i])break;if(i!=n)continue;
  u32 digit=name[9+n];if(digit<'1'||digit>'9')continue;
  const char* ext=".baf";u32 ex=4;
  for(i=0;i<ex;i++)if(name[10+n+i]!=(u8)ext[i])break;
  if(i==ex)return command*9+digit-'0';
 }return 0;
}
static bool GestureIndex(void* file){
 for(auto& e:gesture_entries){e.present=0;e.shortIncompatible=false;}
 if(gesture_archive_bytes<22||gesture_archive_bytes>268435456u)return false;
 u32 tail=gesture_archive_bytes<65557?gesture_archive_bytes:65557;if(!GestureReadAt(file,gesture_archive_bytes-tail,gesture_zip_tail,tail))return false;
 u32 pos=tail-22;bool found=false;for(;;){if(*(u32*)(gesture_zip_tail+pos)==0x06054b50&&pos+22+*(unsigned short*)(gesture_zip_tail+pos+20)==tail){found=true;break;}if(!pos)break;--pos;}if(!found)return false;
 const u8* e=gesture_zip_tail+pos;u32 count=*(unsigned short*)(e+10),bytes=*(u32*)(e+12),at=*(u32*)(e+16);
 if(*(unsigned short*)(e+4)||*(unsigned short*)(e+6)||*(unsigned short*)(e+8)!=count||count>8192||bytes>8388608||at>gesture_archive_bytes||bytes>gesture_archive_bytes-at||at+bytes!=gesture_archive_bytes-tail+pos)return false;
 gesture_central_start=at;u32 end=at+bytes;
 for(u32 k=0;k<count;k++){
  u8 h[46];if(at>end||46>end-at||!GestureReadAt(file,at,h,46)||*(u32*)h!=0x02014b50)return false;
  u32 n=*(unsigned short*)(h+28),extra=*(unsigned short*)(h+30),comment=*(unsigned short*)(h+32),advance=46+n+extra+comment;
  if(advance>end-at||*(unsigned short*)(h+34))return false;u32 id=0;u8 name[128];
  if(n<=128){if(!GestureReadAt(file,at+46,name,n))return false;id=GestureRegisteredName(name,n);}
  if(id){GestureDynamicEntry& entry=gesture_entries[id-1];if(entry.present){entry.present=2;}else{
   entry.offset=*(u32*)(h+42);entry.packed=*(u32*)(h+20);entry.unpacked=*(u32*)(h+24);entry.crc=*(u32*)(h+16);entry.method=*(unsigned short*)(h+10);entry.flags=*(unsigned short*)(h+8);
   entry.present=((entry.unpacked>=63&&entry.unpacked<=80000)&&entry.packed>0&&entry.packed<=80000&&(entry.method==0||entry.method==8)&&!(entry.flags&~0x808u))?1:2;
  }}at+=advance;
 }
 return at==end;
}
static bool GestureReadPoseEntry(void* file,u32 id,GestureClip& clip){
 if(!id||id>99)return false;const GestureDynamicEntry& e=gesture_entries[id-1];if(e.present!=1)return false;
 u8 h[30],name[128];if(e.offset>gesture_central_start||30>gesture_central_start-e.offset||!GestureReadAt(file,e.offset,h,30)||*(u32*)h!=0x04034b50||*(unsigned short*)(h+6)!=e.flags||*(unsigned short*)(h+8)!=e.method)return false;
 u32 n=*(unsigned short*)(h+26),extra=*(unsigned short*)(h+28),data=e.offset+30+n+extra;
 if(n>128||data<e.offset||data>gesture_central_start||e.packed>gesture_central_start-data||!GestureReadAt(file,e.offset+30,name,n)||GestureRegisteredName(name,n)!=id)return false;
 if(!(e.flags&8)&&(*(u32*)(h+14)!=e.crc||*(u32*)(h+18)!=e.packed||*(u32*)(h+22)!=e.unpacked))return false;
 u8* output=clip.buffer;
 if(e.method==0){if(e.packed!=e.unpacked||!GestureReadAt(file,data,output,e.unpacked))return false;}
 else{if(!GestureReadAt(file,data,gesture_packed,e.packed))return false;u32 size=e.unpacked;if(tinf_uncompress(output,&size,gesture_packed,e.packed)!=TINF_OK||size!=e.unpacked)return false;}
 if(GestureCRC(output,e.unpacked)!=e.crc)return false;
 return clip.GestureBafDecode(output,e.unpacked);
}
// One file handle per event. A replace or rewrite invalidates the index and
// lookup keys, but the playing and queued clips keep their own immutable bytes.
struct GestureFileStamp {u32 volume,indexHigh,indexLow,size,writeLow,writeHigh;};
static bool GestureStamp(void* file,GestureFileStamp& out){
 typedef void* (__stdcall* Module)(const char*);
 typedef void* (__stdcall* Proc)(void*,const char*);
 typedef int (__stdcall* Info)(void*,u32*);
 void* kernel=(*engine<Module*>(0x87f148))("kernel32.dll");
 if(!kernel)return false;
 auto info=(Info)(*engine<Proc*>(0x87f14c))(kernel,"GetFileInformationByHandle");
 u32 data[13]; // BY_HANDLE_FILE_INFORMATION
 if(!info||!info(file,data)||data[8])return false;
 out={data[7],data[11],data[12],data[9],data[5],data[6]};
 return true;
}
static bool GestureSameStamp(const GestureFileStamp& old,const GestureFileStamp& stamp){
 return old.volume==stamp.volume&&old.indexHigh==stamp.indexHigh&&old.indexLow==stamp.indexLow&&
  old.size==stamp.size&&old.writeLow==stamp.writeLow&&old.writeHigh==stamp.writeHigh;
}
static constexpr u32 GestureCacheSize=4;
static GestureClip gesture_clips[GestureCacheSize];
static bool gesture_cached[GestureCacheSize],gesture_indexed;
static u32 gesture_evict;
static GestureFileStamp gesture_stamp;
static bool GestureEnsureIndex(void* file){
 GestureFileStamp stamp;
 bool known=GestureStamp(file,stamp)&&stamp.size==gesture_archive_bytes;
 if(known&&gesture_indexed&&GestureSameStamp(gesture_stamp,stamp))return true;
 gesture_indexed=false;
 for(u32 i=0;i<GestureCacheSize;i++)gesture_cached[i]=false;
 for(auto& pool:GesturePools)pool.count=0;
 if(!GestureIndex(file))return false;
 if(known){gesture_stamp=stamp;gesture_indexed=true;}
 return true;
}
static GestureClip* GestureFetch(void* file,u32 id,GestureClip* playing,GestureClip* queued){
 for(u32 i=0;i<GestureCacheSize;i++)
  if(gesture_cached[i]&&gesture_clips[i].id==id)return &gesture_clips[i];
 for(u32 n=0;n<GestureCacheSize;n++){
  u32 i=gesture_evict++%GestureCacheSize;
  GestureClip* clip=&gesture_clips[i];
  if(clip==playing||clip==queued)continue;
  gesture_cached[i]=false;
  gesture_io_failed=false;
  if(!GestureReadPoseEntry(file,id,*clip)){
   // Only deterministic failures live until the next archive revision.
   if(!gesture_io_failed)gesture_entries[id-1].present=3;
   return nullptr;
  }
  clip->id=id;gesture_cached[i]=gesture_indexed;
  return clip;
 }
 return nullptr;
}
