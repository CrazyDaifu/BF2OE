#pragma once
// Registered names are fixed; archive contents/offsets/hashes are discovered.
extern "C" void* __cdecl memset(void*,int,unsigned int);
#pragma function(memset)
extern "C" void* __cdecl memset(void* p,int c,unsigned int n){volatile u8* b=(volatile u8*)p;for(u32 i=0;i<n;i++)b[i]=(u8)c;return p;}
#include "GestureInflater.h"
struct GesturePool {u32 count,assets[9];};
static GesturePool GesturePools[11];
struct GestureDynamicEntry {u32 offset,packed,unpacked,crc,method,flags,present;};
static GestureDynamicEntry gesture_entries[99];
static u32 gesture_archive_bytes,gesture_central_start;
static u8 gesture_zip_tail[65557],gesture_packed[80000];
// ZIP's own integrity check; no publisher hash whitelist. Two nibble steps/byte.
static u32 GestureCRC(const u8* p,u32 n){
 static const u32 table[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
 u32 c=0xffffffffu;for(u32 i=0;i<n;i++){c^=p[i];c=(c>>4)^table[c&15];c=(c>>4)^table[c&15];}return c^0xffffffffu;
}
static bool GestureReadAt(void* file,u32 offset,u8* out,u32 bytes){
 typedef u32 (__stdcall* Seek)(void*,long,long*,u32);typedef int (__stdcall* Read)(void*,void*,u32,u32*,void*);
 if(offset>gesture_archive_bytes||bytes>gesture_archive_bytes-offset)return false;
 if((*engine<Seek*>(0x87f194))(file,(long)offset,0,0)!=offset)return false;
 u32 got=0;return (*engine<Read*>(0x87f0dc))(file,out,bytes,&got,0)&&got==bytes;
}
static void* GestureOpen(){
 char path[512];typedef u32 (__stdcall* Path)(void*,char*,u32);u32 n=(*engine<Path*>(0x87f134))(0,path,512);
 if(!n||n>=512)return 0;while(n&&path[n-1]!=92&&path[n-1]!='/')--n;if(!n)return 0;
 const char directory[]="BF2OE\\resources\\";for(u32 k=0;directory[k];++k){if(n+1>=512)return 0;path[n++]=directory[k];}u32 j=0;while(GestureArchiveName[j]){if(n+j+1>=512)return 0;path[n+j]=GestureArchiveName[j];++j;}path[n+j]=0;
 unsigned short wide[512];for(j=0;path[j];j++){if((u8)path[j]>=128)return 0;wide[j]=(u8)path[j];}wide[j]=0;
 typedef void* (__stdcall* Open)(const unsigned short*,u32,u32,void*,u32,u32,void*);typedef u32 (__stdcall* Size)(void*,u32*);
 void* file=(*engine<Open*>(0x87f110))(wide,0x80000000,1,0,3,0x80,0);if(file==(void*)0xffffffffu)return 0;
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
 for(u32 i=0;i<99;i++)gesture_entries[i].present=0;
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
static bool GestureReadPoseEntry(void* file,u32 id){
 if(!id||id>99)return false;const GestureDynamicEntry& e=gesture_entries[id-1];if(e.present!=1)return false;
 u8 h[30],name[128];if(e.offset>gesture_central_start||30>gesture_central_start-e.offset||!GestureReadAt(file,e.offset,h,30)||*(u32*)h!=0x04034b50||*(unsigned short*)(h+6)!=e.flags||*(unsigned short*)(h+8)!=e.method)return false;
 u32 n=*(unsigned short*)(h+26),extra=*(unsigned short*)(h+28),data=e.offset+30+n+extra;
 if(n>128||data<e.offset||data>gesture_central_start||e.packed>gesture_central_start-data||!GestureReadAt(file,e.offset+30,name,n)||GestureRegisteredName(name,n)!=id)return false;
 if(!(e.flags&8)&&(*(u32*)(h+14)!=e.crc||*(u32*)(h+18)!=e.packed||*(u32*)(h+22)!=e.unpacked))return false;
 u8* output=(u8*)gesture_bytes;
 if(e.method==0){if(e.packed!=e.unpacked||!GestureReadAt(file,data,output,e.unpacked))return false;}
 else{if(!GestureReadAt(file,data,gesture_packed,e.packed))return false;u32 size=e.unpacked;if(tinf_uncompress(output,&size,gesture_packed,e.packed)!=TINF_OK||size!=e.unpacked)return false;}
 if(GestureCRC(output,e.unpacked)!=e.crc)return false;
 return GestureBafDecode(output,e.unpacked);
}
static bool GestureReadPose(void* file,u32 id){return GestureReadPoseEntry(file,id);}
static bool GestureRefresh(u32 command){
 if(!command||command>11)return false;GesturePool& pool=GesturePools[command-1];pool.count=0;gesture_asset=0;++RadialGestureDebug.resourceAttempts;
 void* file=GestureOpen();if(!file){RadialGestureDebug.resourceReason=4;return false;}
 bool indexed=GestureIndex(file);if(indexed){for(u32 digit=1;digit<=9;digit++){u32 id=(command-1)*9+digit;if(GestureReadPose(file,id))pool.assets[pool.count++]=id;}}
 GestureClose(file);RadialGestureDebug.resourceReason=indexed?(pool.count?0:6):8;return indexed&&pool.count;
}
static bool GestureLoad(u32 id){
 gesture_asset=0;void* file=GestureOpen();if(!file){RadialGestureDebug.resourceReason=4;return false;}
 bool ok=GestureIndex(file)&&GestureReadPose(file,id);GestureClose(file);if(!ok){RadialGestureDebug.resourceReason=7;return false;}
 gesture_asset=id;++RadialGestureDebug.resourceReady;RadialGestureDebug.resourceReason=0;return true;
}
