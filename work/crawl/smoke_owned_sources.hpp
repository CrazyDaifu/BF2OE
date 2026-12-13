#pragma once
namespace SmokeOwnedMount {
struct FileInfo { unsigned sizeLow,sizeHigh,timeLow,timeHigh; };
// stat returns 1 for a regular file, 0 for missing, -1 for unknown/error.
typedef int (*StatPath)(void*,const unsigned short*,FileInfo*);
inline unsigned g16(const unsigned char* p){return unsigned(p[0])|(unsigned(p[1])<<8);}
inline unsigned g32(const unsigned char* p){return g16(p)|(g16(p+2)<<16);}
inline char sourceLower(char c){return c>='A'&&c<='Z'?char(c+('a'-'A')):c;}
// The ZIP filename is not an authority: bind its source table to the mod
// freshly obtained from FileManager by requiring both actual archive configs.
inline bool isModConfig(const unsigned char* data,unsigned n,const char* mod,const char* suffix){
 if(!data||!mod||!suffix||!*mod)return false;
 const char prefix[]="mods/";unsigned at=0;
 for(unsigned i=0;prefix[i];++i,++at){if(at>=n)return false;unsigned c=g16(data+2*at);if(c>127||sourceLower((char)c)!=prefix[i])return false;}
 for(unsigned i=0;mod[i];++i,++at){if(at>=n)return false;unsigned c=g16(data+2*at);if(c>127||sourceLower((char)c)!=sourceLower(mod[i]))return false;}
 for(unsigned i=0;suffix[i];++i,++at){if(at>=n)return false;unsigned c=g16(data+2*at);if(c>127||sourceLower((char)c)!=sourceLower(suffix[i]))return false;}
 return at==n;
}
inline bool sourceGuard(const unsigned char* data,unsigned length,const char* exeDir,const char* mod,StatPath stat,void* ctx){
 const unsigned char magic[8]={'S','M','K','S','R','C','1',0};
 if(!data||!exeDir||!mod||!*mod||!stat||length<12||length>65536)return false;
 for(unsigned i=0;i<8;++i)if(data[i]!=magic[i])return false;
 unsigned count=g32(data+8),at=12;if(!count||count>512)return false;
 unsigned short root[512];unsigned nr=0;while(exeDir[nr]){unsigned char c=(unsigned char)exeDir[nr];if(c<32||c>=127||nr>=379)return false;root[nr]=c;++nr;}
 if(!nr)return false;if(root[nr-1]!='/'&&root[nr-1]!='\\')root[nr++]='\\';
 bool server=false,client=false;
 for(unsigned i=0;i<count;++i){
  if(at>length||20>length-at)return false;unsigned n=g16(data+at),flags=g16(data+at+2);
  unsigned sizeLow=g32(data+at+4),sizeHigh=g32(data+at+8),timeLow=g32(data+at+12),timeHigh=g32(data+at+16);at+=20;
  if(!n||n>500||flags>1||2*n>length-at||nr+n>=511)return false;
  unsigned short path[512];for(unsigned j=0;j<nr;++j)path[j]=root[j];
  unsigned seg=0;bool previousSlash=true;
  for(unsigned j=0;j<n;++j){unsigned short ch=(unsigned short)g16(data+at+2*j);
   if(!ch||ch<32||ch==':'||ch=='\\'||ch=='<'||ch=='>'||ch=='"'||ch=='|'||ch=='?'||ch=='*')return false;
   if(ch=='/'){
    if(previousSlash||seg==0)return false;
    if((seg==1&&path[nr+j-1]=='.')||(seg==2&&path[nr+j-1]=='.'&&path[nr+j-2]=='.'))return false;
    previousSlash=true;seg=0;path[nr+j]='\\';
   }else{previousSlash=false;++seg;path[nr+j]=ch;}
  }
  if(previousSlash||(seg==1&&path[nr+n-1]=='.')||(seg==2&&path[nr+n-1]=='.'&&path[nr+n-2]=='.'))return false;
  const bool isServer=isModConfig(data+at,n,mod,"/serverarchives.con");
  const bool isClient=isModConfig(data+at,n,mod,"/clientarchives.con");
  if((isServer&&(server||flags!=1))||(isClient&&(client||flags!=1)))return false;
  server=server||isServer;client=client||isClient;
  path[nr+n]=0;at+=2*n;FileInfo actual={};int state=stat(ctx,path,&actual);
  if(flags==0){if(sizeLow||sizeHigh||timeLow||timeHigh||state!=0)return false;}
  else if(state!=1||actual.sizeLow!=sizeLow||actual.sizeHigh!=sizeHigh||actual.timeLow!=timeLow||actual.timeHigh!=timeHigh)return false;
 }
 return at==length&&server&&client;
}
}
