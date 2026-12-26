#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <atomic>
#define __declspec(x)
#define __stdcall
using U=uint32_t;
#define BF2OE_EXTRA_DIAGNOSTIC_HOST_TEST
static U hostLastError=77;static volatile U* ExtraDiagnosticHostLastError(){return &hostLastError;}
static long _InterlockedCompareExchange(volatile long*p,long x,long expected){return __sync_val_compare_and_swap(p,expected,x);}
static long _InterlockedExchange(volatile long*p,long x){return __sync_lock_test_and_set(p,x);}
static long _InterlockedIncrement(volatile long*p){return __sync_add_and_fetch(p,1);}
#include "../../work/native/custom_kit_p349/extra_diagnostic.hpp"
using namespace ExtraDiagnostic;
static std::string bytes;static U opens=0,closes=0,dirs=0,mode=0,flagsSeen=0;static bool openFail=false,partial=false,recursive=false;static unsigned checks=0;
static void ck(bool x,const char*m){++checks;if(!x){std::printf("FAIL %s\n",m);std::exit(2);}}
static U scalar(){return 123;}static U getError(){return 5;}
static U getPath(U,unsigned short*p,U){const char*s="G:\\BF2\\BF2.exe";U n=0;while(*s)p[n++]=*s++;p[n]=0;return n;}
static int makeDir(const unsigned short*,void*){++dirs;return 1;}
static void* fakeOpen(const unsigned short*,U,U,void*,U disposition,U flags,void*){hostLastError=5;++opens;mode=disposition;flagsSeen=flags;if(openFail)return (void*)-1;if(disposition==2)bytes.clear();return (void*)1;}
static int fakeWrite(void*,const void*p,U n,U*out,void*){if(recursive){recursive=false;Record nested={};U before=hostLastError;emit(nested);ck(hostLastError==before,"busy path preserves last error");}*out=partial?n-1:n;bytes.append((const char*)p,*out);return 1;}
static int fakeClose(void*){++closes;return 1;}
static void reset(){std::memset(&CustomKitP349ExtraDiagnostic,0,sizeof(CustomKitP349ExtraDiagnostic));fileCount=0;pathReady=false;bytes.clear();opens=closes=dirs=0;openFail=partial=recursive=false;pid=thread=tick=scalar;error=getError;modulePath=getPath;directory=makeDir;open=fakeOpen;write=fakeWrite;close=fakeClose;}
int main(){
 static_assert(sizeof(Record)==84,"32-bit diagnostic record");
 reset();Record r={};r.kind=Create;r.kit=0xdeadbeef;r.item=0xffffffff;r.proxy=1;
 r.source=3;hostLastError=77;emit(r);ck(hostLastError==77,"success preserves last error");ck(CustomKitP349ExtraDiagnostic.records[0].source==3,"explicit source copied");ck(CustomKitP349ExtraDiagnostic.writes==1&&closes==1,"write+close synchronous");ck(dirs==2&&mode==2&&flagsSeen==0x80000080,"path directories and write through");
 ck(bytes.find("DEADBEEF")!=std::string::npos,"invalid-looking scalar not dereferenced");
 std::string name;for(U i=0;path[i];++i)name.push_back((char)path[i]);ck(name=="G:\\BF2\\BF2OE\\logs\\BF2OE.ExtraDiag.0000007B.txt","per PID path");
 recursive=true;emit(r);ck(CustomKitP349ExtraDiagnostic.skipped==1&&CustomKitP349ExtraDiagnostic.sequence==2,"recursive logging nonblocking no overwrite");
 for(U i=2;i<FileEvents;++i)emit(r);ck(CustomKitP349ExtraDiagnostic.sequence==FileEvents&&CustomKitP349ExtraDiagnostic.overwritten==FileEvents-Capacity,"fixed ring overflow counted");
 ck(bytes.size()<6*1024*1024,"bounded file before rotation");emit(r);ck(CustomKitP349ExtraDiagnostic.rotations==1&&fileCount==1&&bytes.size()<768,"bounded rotation");
 reset();hostLastError=88;openFail=true;for(U i=0;i<12;++i)emit(r);ck(hostLastError==88,"failure and disabled paths preserve last error");ck(opens==8&&CustomKitP349ExtraDiagnostic.sequence==12&&CustomKitP349ExtraDiagnostic.errors==8,"failed IO stops after eight while ring continues");
 reset();hostLastError=99;partial=true;emit(r);ck(hostLastError==99,"partial write preserves last error");ck(CustomKitP349ExtraDiagnostic.errors==1&&closes==1&&!CustomKitP349ExtraDiagnostic.writes,"partial write error close");
 std::printf("PASS %u checks; actual production header with mocked Win32 I/O, no BF2 run\n",checks);
}
