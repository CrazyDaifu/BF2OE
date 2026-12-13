#pragma once
// Smoke overlay admission. No game addresses or filesystem writes here.
// The caller supplies bounded local copies, never a borrowed engine string.
namespace SmokeOwnedMount {
enum Result { Disabled, Closed, BadFileManager, BadModPath, BadExePath,
              NoArchive, InvalidArchive, MountFailed, Mounted, AlreadyMounted, ModChanged };
struct State { void* fs; bool mounted; char mod[129]; };
inline char lower(char c) { return c>='A'&&c<='Z' ? char(c+('a'-'A')) : c; }
inline bool slash(char c) { return c=='/'||c=='\\'; }
inline bool equal(const char* a,const char* b) {
 while(*a&&*b) { if(lower(*a++)!=lower(*b++)) return false; }return !*a&&!*b;
}
inline bool reserved(const char* mod) {
 char stem[129];unsigned n=0;while(mod[n]&&mod[n]!='.'&&n<128){stem[n]=lower(mod[n]);++n;}stem[n]=0;
 if(equal(stem,"con")||equal(stem,"prn")||equal(stem,"aux")||equal(stem,"nul")||equal(stem,"conin$")||equal(stem,"conout$"))return true;
 return n==4&&((stem[0]=='c'&&stem[1]=='o'&&stem[2]=='m')||(stem[0]=='l'&&stem[1]=='p'&&stem[2]=='t'))&&stem[3]>='1'&&stem[3]<='9';
}
inline bool modFromPath(const char* path,char (&mod)[129]) {
 if(!path)return false;
 const char prefix[]="mods";for(unsigned j=0;j<4;++j)if(!path[j]||lower(path[j])!=prefix[j])return false;
 if(!slash(path[4]))return false;
 unsigned i=5,n=0;for(;path[i]&&!slash(path[i]);++i) {
  unsigned char c=(unsigned char)path[i];
  if(c<32||c>=127||c=='<'||c=='>'||c==':'||c=='"'||c=='|'||c=='?'||c=='*'||n>=128)return false;
  mod[n++]=lower((char)c);
 }
 if(!n||mod[0]==' '||mod[n-1]==' '||mod[n-1]=='.')return false;
 mod[n]=0;if(equal(mod,".")||equal(mod,"..")||reserved(mod))return false;
 while(path[i]&&slash(path[i]))++i;
 return path[i]==0;
}
inline bool archivePath(const char* exeDir,const char* mod,char (&out)[512]) {
 if(!exeDir||!mod)return false;unsigned n=0;
 while(exeDir[n]){unsigned char c=(unsigned char)exeDir[n];if(c<32||c>=127||n>=380)return false;out[n]=(char)c;++n;}
 if(!n)return false;if(!slash(out[n-1]))out[n++]='\\';
 const char middle[]="BF2OE\\resources\\smoke\\";for(unsigned i=0;middle[i];++i)out[n++]=middle[i];
 for(unsigned i=0;mod[i];++i){if(n+5>=512)return false;out[n++]=mod[i];}
 const char end[]=".zip";for(unsigned i=0;i<sizeof(end);++i)out[n++]=end[i];return true;
}
template<class Ops> Result onPermit(Ops& ops,State& state,void* fs,unsigned mode,unsigned enabled) {
 if(enabled!=1)return Disabled;
 if(!(mode&255))return Closed;
 if(!ops.fileManagerReady(fs))return BadFileManager;
 char writePath[512]={},mod[129]={},root[512]={},archive[512]={};
 if(!ops.writePath(fs,writePath,sizeof(writePath))||!modFromPath(writePath,mod))return BadModPath;
 if(state.fs!=fs){state.fs=fs;state.mounted=false;state.mod[0]=0;}
 if(state.mounted){
  if(!equal(state.mod,mod))return ModChanged;
  if(ops.markerPresent(fs))return AlreadyMounted;
  state.mounted=false;state.mod[0]=0;
 }
 if(!ops.exeDirectory(root,sizeof(root))||!archivePath(root,mod,archive))return BadExePath;
 if(!ops.archiveExists(archive))return NoArchive;
 if(!ops.archiveValid(archive,mod))return InvalidArchive;
 if(!ops.mount(fs,archive,"Objects"))return MountFailed;
 state.mounted=true;unsigned i=0;for(;mod[i];++i)state.mod[i]=mod[i];state.mod[i]=0;
 return Mounted;
}
}
