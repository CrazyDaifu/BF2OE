#pragma once
// Minimal structural gate for an owned overlay, not a whole-file hash.
// Required marker is ZIP_STORED and compared verbatim; the engine remains
// responsible for opening the archive and its other members.
namespace SmokeOwnedMount {
typedef bool (*ReadAt)(void*,unsigned,void*,unsigned);
typedef bool (*CheckSources)(const unsigned char*,unsigned,void*);
inline unsigned z16(const unsigned char* p){return unsigned(p[0])|(unsigned(p[1])<<8);}
inline unsigned z32(const unsigned char* p){return z16(p)|(z16(p+2)<<16);}
inline bool markerName(const unsigned char* p,unsigned n) {
 const char name[]="BF2OE_Smoke/runtime.marker";if(n!=sizeof(name)-1)return false;
 for(unsigned i=0;i<n;++i)if(p[i]!=(unsigned char)name[i])return false;return true;
}
inline bool sourceName(const unsigned char* p,unsigned n) {
 const char name[]="BF2OE_Smoke/runtime.sources";if(n!=sizeof(name)-1)return false;
 for(unsigned i=0;i<n;++i)if(p[i]!=(unsigned char)name[i])return false;return true;
}
inline bool zipValid(void* f,unsigned size,ReadAt read,CheckSources check,void* context) {
 static unsigned char tail[65557];
 static unsigned char sources[65536];
 if(!f||!read||!check||size<22||size>64u*1024u*1024u)return false;
 unsigned take=size<sizeof(tail)?size:unsigned(sizeof(tail));if(!read(f,size-take,tail,take))return false;
 unsigned pos=take-22;for(;;){if(z32(tail+pos)==0x06054b50u&&pos+22+z16(tail+pos+20)==take)break;if(!pos)return false;--pos;}
 const unsigned char* end=tail+pos;unsigned count=z16(end+10),central=z32(end+16),bytes=z32(end+12);
 if(z16(end+4)||z16(end+6)||z16(end+8)!=count||!count||count>1024||central>size||bytes>size-central||central+bytes!=size-take+pos)return false;
 unsigned at=central;bool found=false,sourceFound=false;const char marker[]="BF2OE_SMOKE_OVERLAY_V1\n";
 for(unsigned i=0;i<count;++i){
  unsigned char h[46],name[512];if(at>central+bytes||46>central+bytes-at||!read(f,at,h,46)||z32(h)!=0x02014b50u||z16(h+34))return false;
  unsigned n=z16(h+28),extra=z16(h+30),comment=z16(h+32),flags=z16(h+8),method=z16(h+10),packed=z32(h+20),unpacked=z32(h+24),off=z32(h+42);
  if(!n||n>=sizeof(name)||46+n+extra+comment>central+bytes-at||(flags&~0x808u)||(method!=0&&method!=8)||off>=central||!read(f,at+46,name,n))return false;
  if(name[0]=='/'||name[0]=='\\')return false;
  for(unsigned j=0;j<n;++j){if(name[j]<32||name[j]=='\\'||name[j]==':'||!name[j])return false;if(name[j]=='.'&&j+1<n&&name[j+1]=='.'&&(j==0||name[j-1]=='/')&&(j+2==n||name[j+2]=='/'))return false;}
  if(markerName(name,n)){
   unsigned char lh[30],ln[26],value[sizeof(marker)-1];
   if(found||method!=0||packed!=sizeof(value)||unpacked!=sizeof(value)||off>central||30>central-off||!read(f,off,lh,30)||z32(lh)!=0x04034b50u||z16(lh+6)!=flags||z16(lh+8)!=0||z16(lh+26)!=n)return false;
   unsigned data=off+30+n+z16(lh+28);if(data<off||data>central||sizeof(value)>central-data||!read(f,off+30,ln,n)||!read(f,data,value,sizeof(value)))return false;
   for(unsigned j=0;j<n;++j)if(name[j]!=ln[j])return false;
   for(unsigned j=0;j<sizeof(value);++j)if(value[j]!=(unsigned char)marker[j])return false;
   found=true;
  }
  if(sourceName(name,n)){
   unsigned char lh[30],ln[27];
   if(sourceFound||method!=0||packed!=unpacked||unpacked<12||unpacked>sizeof(sources)||off>central||30>central-off||!read(f,off,lh,30)||z32(lh)!=0x04034b50u||z16(lh+6)!=flags||z16(lh+8)!=0||z16(lh+26)!=n)return false;
   unsigned data=off+30+n+z16(lh+28);if(data<off||data>central||unpacked>central-data||!read(f,off+30,ln,n)||!read(f,data,sources,unpacked))return false;
   for(unsigned j=0;j<n;++j)if(name[j]!=ln[j])return false;
   if(!check(sources,unpacked,context))return false;sourceFound=true;
  }
  at+=46+n+extra+comment;
 }
 return found&&sourceFound&&at==central+bytes;
}
}
