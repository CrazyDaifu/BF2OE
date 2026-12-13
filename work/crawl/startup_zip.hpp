#pragma once
#ifndef STARTUP_ZIP_FIXTURE
extern "C" void* __cdecl memset(void*,int,unsigned int);
#pragma function(memset)
extern "C" void* __cdecl memset(void* dst,int v,unsigned int n){volatile unsigned char* out=(volatile unsigned char*)dst;for(unsigned int i=0;i<n;i++)out[i]=(unsigned char)v;return dst;}
#endif
#pragma warning(push)
#pragma warning(disable:4244 4018 4005)
#include "../native/action_core/GestureInflater.h"
#pragma warning(pop)
typedef bool (*StartupRead)(void*,unsigned int,void*,unsigned int);
static unsigned int SZ32(const unsigned char* p){return (unsigned int)p[0]|((unsigned int)p[1]<<8)|((unsigned int)p[2]<<16)|((unsigned int)p[3]<<24);}
static unsigned int SZ16(const unsigned char* p){return (unsigned int)p[0]|((unsigned int)p[1]<<8);}
static unsigned int SZCRC(const unsigned char* p,unsigned int n){unsigned int c=~0u;for(unsigned int i=0;i<n;i++){c^=p[i];for(unsigned int j=0;j<8;j++)c=(c>>1)^(0xedb88320u&(0u-(c&1)));}return ~c;}
static bool StartupZipValid(void* file,unsigned int size,StartupRead read,const unsigned char* expectedIdentity){
 static unsigned char tail[65557],packed[80000],plain[80000];
 static unsigned int starts[512],ends[512],names[512];
 if(size<22||size>268435456u)return false;
 unsigned int tailSize=size<65557?size:65557;if(!read(file,size-tailSize,tail,tailSize))return false;
 unsigned int e=tailSize-22;for(;;){if(SZ32(tail+e)==0x06054b50u&&e+22+SZ16(tail+e+20)==tailSize)break;if(!e)return false;--e;}
 const unsigned char* end=tail+e;unsigned int count=SZ16(end+10),central=SZ32(end+16),bytes=SZ32(end+12);
 if(SZ16(end+4)||SZ16(end+6)||SZ16(end+8)!=count||!count||count>512||central>size||bytes>size-central||central+bytes!=size-tailSize+e)return false;
 unsigned int at=central,total=0;bool identity=false;
 for(unsigned int k=0;k<count;k++){
  unsigned char h[46],name[240],local[30],localName[240];
  if(at>central+bytes||46>central+bytes-at||!read(file,at,h,46)||SZ32(h)!=0x02014b50u||SZ16(h+34))return false;
  unsigned int n=SZ16(h+28),extra=SZ16(h+30),comment=SZ16(h+32),flags=SZ16(h+8),method=SZ16(h+10),compressed=SZ32(h+20),unpacked=SZ32(h+24),off=SZ32(h+42);
  if(!n||n>240||46+n+extra+comment>central+bytes-at||flags&~0x808u||(method!=0&&method!=8)||unpacked>80000||compressed>80000||!read(file,at+46,name,n))return false;
  for(unsigned int j=0;j<n;j++){if(name[j]<32||name[j]>=128||name[j]=='\\'||name[j]==':'||name[j]==0)return false;if(name[j]=='.'&&j+1<n&&name[j+1]=='.')return false;}
  if(name[0]=='/')return false;names[k]=SZCRC(name,n);for(unsigned int j=0;j<k;j++)if(names[k]==names[j])return false;
  if(off>central||30>central-off||!read(file,off,local,30)||SZ32(local)!=0x04034b50u||SZ16(local+6)!=flags||SZ16(local+8)!=method||SZ16(local+26)!=n)return false;
  unsigned int data=off+30+n+SZ16(local+28);if(data<off||data>central||compressed>central-data||!read(file,off+30,localName,n))return false;
  for(unsigned int j=0;j<n;j++)if(name[j]!=localName[j])return false;
  if(!(flags&8)&&(SZ32(local+14)!=SZ32(h+16)||SZ32(local+18)!=compressed||SZ32(local+22)!=unpacked))return false;
  starts[k]=off;ends[k]=data+compressed;for(unsigned int j=0;j<k;j++)if(starts[k]<ends[j]&&starts[j]<ends[k])return false;
  if(total>33554432u-unpacked)return false;total+=unpacked;
  if(!read(file,data,packed,compressed))return false;
  if(method==0){if(compressed!=unpacked)return false;for(unsigned int j=0;j<unpacked;j++)plain[j]=packed[j];}
  else{unsigned int length=unpacked;if(tinf_uncompress(plain,&length,packed,compressed)!=TINF_OK||length!=unpacked)return false;}
  if(SZCRC(plain,unpacked)!=SZ32(h+16))return false;
  const char key[]="meta/native.identity";bool match=n==sizeof(key)-1;for(unsigned int j=0;match&&j<n;j++)if(name[j]!=(unsigned char)key[j])match=false;
  if(match){if(identity||unpacked!=56)return false;for(unsigned int j=0;j<56;j++)if(plain[j]!=expectedIdentity[j])return false;identity=true;}
  at+=46+n+extra+comment;
 }
 return identity&&at==central+bytes;
}
