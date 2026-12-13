#pragma once
// TEMPORARY EXTRA-DIAG/1 build: scalar-only, bounded, synchronous pre-call evidence.
// No game pointer is dereferenced here. I/O can affect timing; never gameplay results.
namespace ExtraDiagnostic {
static const U Capacity=128,FileEvents=16384;
static_assert(sizeof(U)==4,"EXTRA-DIAG requires 32-bit scalar ABI");
enum Kind {Create=1,Drop=2,Select=3,Rebuild=4};
// Target is verified 32-bit Windows: FS:[18h]=TEB self, TEB+34h=LastErrorValue.
// Save before even API resolution; restore on success, failure and busy returns.
static volatile U* lastErrorCell(){
#ifdef BF2OE_EXTRA_DIAGNOSTIC_HOST_TEST
 return ::ExtraDiagnosticHostLastError();
#else
 return (volatile U*)(__readfsdword(0x18)+0x34);
#endif
}
struct ErrorScope {volatile U* cell;U saved;ErrorScope():cell(lastErrorCell()),saved(*cell){}~ErrorScope(){*cell=saved;}};
struct Record {U sequence,pid,thread,tick,kind,source,phase,kit,id,temp,head,node,item,itemId,target,proxy,proxyObject,count,selected1,selected2,selected3;};
struct State {U magic,version,sequence,writes,errors,rotations,overwritten,lastError,consecutiveErrors;volatile long busy,skipped;Record records[Capacity];};
extern "C" __declspec(dllexport) State CustomKitP349ExtraDiagnostic={0x31445845,1};
typedef U (__stdcall* Module)(const char*);typedef U (__stdcall* Proc)(U,const char*);
typedef U (__stdcall* Scalar)();typedef U (__stdcall* ModulePath)(U,unsigned short*,U);
typedef int (__stdcall* Directory)(const unsigned short*,void*);
typedef void* (__stdcall* Open)(const unsigned short*,U,U,void*,U,U,void*);
typedef int (__stdcall* Write)(void*,const void*,U,U*,void*);typedef int (__stdcall* Close)(void*);
static Scalar pid=0,thread=0,tick=0,error=0;static ModulePath modulePath=0;static Directory directory=0;static Open open=0;static Write write=0;static Close close=0;
static unsigned short path[1024];static char text[768];static U length=0,fileCount=0;static bool pathReady=false;
static bool resolve(){
 if(pid&&thread&&tick&&error&&modulePath&&directory&&open&&write&&close)return true;
 Module module=*(Module*)0x87f148;Proc proc=*(Proc*)0x87f14c;if(!module||!proc)return false;U kernel=module("kernel32.dll");if(!kernel)return false;
 pid=(Scalar)proc(kernel,"GetCurrentProcessId");thread=(Scalar)proc(kernel,"GetCurrentThreadId");tick=(Scalar)proc(kernel,"GetTickCount");error=(Scalar)proc(kernel,"GetLastError");
 modulePath=(ModulePath)proc(kernel,"GetModuleFileNameW");directory=(Directory)proc(kernel,"CreateDirectoryW");open=(Open)proc(kernel,"CreateFileW");write=(Write)proc(kernel,"WriteFile");close=(Close)proc(kernel,"CloseHandle");
 return pid&&thread&&tick&&error&&modulePath&&directory&&open&&write&&close;
}
static bool append(U& n,const char* s){while(*s){if(n+1>=1024)return false;path[n++]=(unsigned char)*s++;}path[n]=0;return true;}
static bool mkdir(){return directory(path,0)!=0||error()==183;}
static bool preparePath(U process){
 if(pathReady)return true;U n=modulePath(0,path,1024);if(!n||n>=1024)return false;
 while(n&&path[n-1]!='\\'&&path[n-1]!='/')--n;if(!n)return false;path[n]=0;
 if(!append(n,"BF2OE")||!mkdir()||!append(n,"\\logs")||!mkdir()||!append(n,"\\BF2OE.ExtraDiag."))return false;
 char hex[9];for(U i=0;i<8;++i)hex[i]="0123456789ABCDEF"[(process>>(28-i*4))&15];hex[8]=0;
 pathReady=append(n,hex)&&append(n,".txt");return pathReady;
}
static void literal(const char* s){while(*s&&length<sizeof(text))text[length++]=*s++;}
static void number(U value){literal(" ");for(U shift=32;shift&&length<sizeof(text);){shift-=4;text[length++]="0123456789ABCDEF"[(value>>shift)&15];}}
static void fail(U value){++CustomKitP349ExtraDiagnostic.errors;++CustomKitP349ExtraDiagnostic.consecutiveErrors;CustomKitP349ExtraDiagnostic.lastError=value;}
static void emit(Record r){
 ErrorScope preserveError;
 State& s=CustomKitP349ExtraDiagnostic;if(_InterlockedCompareExchange(&s.busy,1,0)){_InterlockedIncrement(&s.skipped);return;}
 r.sequence=++s.sequence;
 bool api=resolve();if(api){r.pid=pid();r.thread=thread();r.tick=tick();}
 if(r.sequence>Capacity)++s.overwritten;s.records[(r.sequence-1)%Capacity]=r;
 if(!api){fail(127);_InterlockedExchange(&s.busy,0);return;}
 if(s.consecutiveErrors>=8){_InterlockedExchange(&s.busy,0);return;}
 if(!preparePath(r.pid)){fail(error());_InterlockedExchange(&s.busy,0);return;}
 bool reset=fileCount==0||fileCount>=FileEvents;
 length=0;literal("EXTRA-DIAG/1");const U* values=&r.sequence;for(U i=0;i<sizeof(Record)/sizeof(U);++i)number(values[i]);
 number((U)s.skipped);number(s.errors);number(s.rotations+(reset&&fileCount?1:0));literal("\r\n");
 // Per-PID bounded append. WRITE_THROUGH + Close completes before the caller proceeds.
 void* file=open(path,reset?0x40000000u:4u,1,0,reset?2u:4u,0x80000080u,0);
 if(file==(void*)-1){fail(error());_InterlockedExchange(&s.busy,0);return;}
 if(reset){if(fileCount)++s.rotations;fileCount=0;}
 U written=0;bool okay=write(file,text,length,&written,0)!=0&&written==length;U e=okay?0:error();
 if(!close(file)){if(okay)e=error();okay=false;}
 ++fileCount;if(okay){++s.writes;s.consecutiveErrors=0;}else fail(e?e:29);
 _InterlockedExchange(&s.busy,0);
}
}
