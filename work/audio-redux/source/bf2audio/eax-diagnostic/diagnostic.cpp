#include <windows.h>
#include <intrin.h>
// Only stack/private Reverb state; no CRT, globals, worker or persistent handle.
struct Strings {
 char kernel[16], functions[8][32], events[16][24], keys[14][16];
 wchar_t environment[32];
};
struct State { DWORD status,last,count,epoch; wchar_t path[MAX_PATH]; };
static_assert(sizeof(State)==536);
static char* Append(char*p,const char*s){while(*s)*p++=*s++;return p;}
static char* Hex(char*p,DWORD v){*p++='0';*p++='x';for(int i=7;i>=0;--i){unsigned n=(v>>(i*4))&15;*p++=char(n<10?'0'+n:'A'+n-10);}return p;}
static char* Field(char*p,const char*key,DWORD value){return Hex(Append(p,key),value);}
static __declspec(noinline) void Log(unsigned event,unsigned char*base,const Strings*s,unsigned char*reverb,unsigned char*device,DWORD detail){
 auto& state=*reinterpret_cast<State*>(reverb+0xec);
 if(state.status>=2)return;
 if(event>3&&state.last==event)return;
 auto load=*reinterpret_cast<decltype(&LoadLibraryA)*>(base+0x3901c);
 auto resolve=*reinterpret_cast<decltype(&GetProcAddress)*>(base+0x39024);
 auto release=*reinterpret_cast<decltype(&FreeLibrary)*>(base+0x39020);
 HMODULE k=load(s->kernel);if(!k){state.status=3;return;}
 if(!state.status){
  auto env=reinterpret_cast<decltype(&GetEnvironmentVariableW)>(resolve(k,s->functions[0]));
  state.last=state.count=state.epoch=0;
  DWORD n=env?env(s->environment,state.path,MAX_PATH):0;
  state.status=n&&n<MAX_PATH?1:2;
 }
 if(state.status!=1){release(k);return;}
 FARPROC a[7];bool ok=true;
 for(unsigned i=0;i<7;++i){a[i]=resolve(k,s->functions[i+1]);if(!a[i])ok=false;}
 if(!ok){state.status=3;release(k);return;}
 auto create=reinterpret_cast<decltype(&CreateFileW)>(a[0]);auto write=reinterpret_cast<decltype(&WriteFile)>(a[1]);auto close=reinterpret_cast<decltype(&CloseHandle)>(a[2]);
 auto size=reinterpret_cast<decltype(&GetFileSizeEx)>(a[3]);auto tick=reinterpret_cast<decltype(&GetTickCount)>(a[4]);auto tid=reinterpret_cast<decltype(&GetCurrentThreadId)>(a[5]);
 if(event==2||event==3)++state.epoch;
 state.last=event;
 if(state.count==511)event=13;
 char line[512];char*p=line;
 p=Append(p,s->keys[0]);p=Append(p,s->events[event]);
 p=Field(p,s->keys[1],tick());p=Field(p,s->keys[2],tid());p=Field(p,s->keys[3],(DWORD)reverb);p=Field(p,s->keys[4],(DWORD)device);
 p=Field(p,s->keys[5],device?*reinterpret_cast<DWORD*>(device+0x34):0);p=Field(p,s->keys[6],detail);p=Field(p,s->keys[7],state.epoch);
 DWORD hash=2166136261u;for(unsigned i=0;i<112;++i)hash=(hash^reverb[0x70+i])*16777619u;
 p=Field(p,s->keys[8],hash);p=Field(p,s->keys[9],*reinterpret_cast<DWORD*>(reverb+0x7c));
 p=Field(p,s->keys[10],*reinterpret_cast<DWORD*>(reverb+0x84));
 p=Field(p,s->keys[11],(device?DWORD(device[0x74]):0)|(DWORD(base[0x46430])<<8));
 p=Field(p,s->keys[12],state.count+1);
 p=Field(p,s->keys[13],reinterpret_cast<decltype(&GetCurrentProcessId)>(a[6])());*p++='\r';*p++='\n';
 HANDLE file=create(state.path,FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE){state.status=3;release(k);return;}
 LARGE_INTEGER bytes{};DWORD written{};DWORD count=DWORD(p-line);
 if(!size(file,&bytes)||bytes.QuadPart>=1024*1024||!write(file,line,count,&written,nullptr)||written!=count)state.status=3;
 else {++state.count;if(event==13)state.status=2;}
 if(!close(file))state.status=3;
 release(k);
}
extern "C" void __cdecl EaxDiagnostic(unsigned event,unsigned char*base,const Strings*s,unsigned char*reverb,unsigned char*device,DWORD detail){
 // x86 Windows TEB LastErrorValue: instrumentation must not change caller state.
 DWORD error=__readfsdword(0x34);Log(event,base,s,reverb,device,detail);__writefsdword(0x34,error);
}
