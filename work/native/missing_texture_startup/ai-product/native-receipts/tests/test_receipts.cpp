#include <cstdio>
#include <cstdlib>
#include <cstring>
#define _MSC_VER 1930
#define _M_IX86 1
#include "../ai_native_receipts.cpp"
using namespace bf2oe_ai_receipts;
static Word bound, initCount, cleanupCount, absenceCount, initSuccess, guardCount, deinitCount;
static DWORD lastError;
static bool mapPresent, queryUnknown, nativeRelease=true;
static Word guardResult, receiptResult;
static void* argument;
static unsigned char initReturn=1;
extern "C" __attribute__((noreturn)) void __fastfail(unsigned) { std::_Exit(97); }
static Word __cdecl get_bound(void*) { return bound; }
static Word __cdecl init_result(void*, Word module, Word okay) {
    if(module!=bound) std::abort();
    initSuccess=okay; ++initCount; return receiptResult;
}
static Word __cdecl before_cleanup(void*, Word module) {
    if(module!=bound) std::abort();
    ++guardCount; return guardResult;
}
static Word __cdecl absent(void*,Word module) {
    if(module!=bound) std::abort();
    ++absenceCount; bound=0; return receiptResult;
}
static void __cdecl diagnostic(void*,Word,Word,Word) {}
static BOOL WINAPI free_library(HMODULE) { lastError=88; return nativeRelease; }
static BOOL WINAPI from_address(DWORD flags,LPCWSTR,HMODULE* out) {
    if(flags!=6) std::abort(); // NO loader increment; no PIN.
    if(mapPresent){ *out=reinterpret_cast<HMODULE>(uintptr_t(bound)); return 1; }
    *out=nullptr; lastError=queryUnknown?5:ERROR_MOD_NOT_FOUND; return 0;
}
static DWORD WINAPI error() { return lastError; }
static void WINAPI set_error(DWORD value) { lastError=value; }
static unsigned char __cdecl real_init(void* value) { argument=value; lastError=37; return initReturn; }
static void __cdecl real_deinit() { ++deinitCount; lastError=77; }
static unsigned char __thiscall real_cleanup(void*) { ++cleanupCount; return 0x7b; }
static void check(bool okay,const char* label) { if(!okay){std::fprintf(stderr,"FAIL %s\n",label);std::abort();} }
int main(int argc,char**argv) {
    if(argc>1&&!std::strcmp(argv[1],"init-false"))initReturn=0;
    NativeReceiptCallbacks cb={sizeof(cb),1,nullptr,get_bound,init_result,before_cleanup,absent,diagnostic};
    NativeReceiptOperations ops={free_library,from_address,error,set_error};
    NativeReceiptOperations broken=ops; broken.freeLibrary=nullptr;
    check(!configure_native_receipts(cb,broken,0x400000),"reject missing operation");
    check(configure_native_receipts(cb,ops,0x400000),"configure once");
    check(!configure_native_receipts(cb,ops,0x400000),"reject double configure");
    check(!native_receipts_ready(),"trampoline required");
    check(configure_native_receipts_cleanup(real_cleanup),"cleanup configure");
    check(native_receipts_ready(),"ready after configuration");
    const uintptr_t initAddress=reinterpret_cast<uintptr_t>(&real_init);
    check(initAddress>0x241d0&&initAddress<=UINT32_MAX,"test executable must be non-PIE");
    bound=Word(initAddress-0x241d0);
    HMODULE module=reinterpret_cast<HMODULE>(uintptr_t(bound));
    FARPROC actual=reinterpret_cast<FARPROC>(&real_init);
    check(observe_procedure(reinterpret_cast<HMODULE>(0x111000),"initDll",actual,reinterpret_cast<void*>(0x54cee8))==actual,"foreign module untouched");
    check(observe_procedure(module,reinterpret_cast<LPCSTR>(1),actual,reinterpret_cast<void*>(0x54cee7))==actual,"ordinal untouched");
    FARPROC adapted=observe_procedure(module,"initDll",actual,reinterpret_cast<void*>(0x54cee7));
    check(adapted!=actual,"exact native init wrapped");
    typedef unsigned char (__cdecl* Init)(void*);
    check(reinterpret_cast<Init>(adapted)(reinterpret_cast<void*>(0x1234))==initReturn,"real init bool preserved");
    check(initCount==1&&initSuccess==initReturn&&argument==reinterpret_cast<void*>(0x1234)&&lastError==37,"init once and error preserved");
    if(!initReturn) {
        check(observe_free_library(module,reinterpret_cast<void*>(0x54cf02))&&absenceCount==1&&!bound,"failed init native free/absence");
        check(guardCount==1&&cleanupCount==0,"failed init does not invent cleanup call");
        std::puts("PASS init false kept false and actual native unload cleared generation");
        return 0;
    }
    if(argc>1) {
        if(!std::strcmp(argv[1],"foreign-release")) observe_free_library(module,reinterpret_cast<void*>(0x1111));
        if(!std::strcmp(argv[1],"foreign-init")) observe_procedure(module,"initDll",actual,reinterpret_cast<void*>(0x1111));
        if(!std::strcmp(argv[1],"active-cleanup"))guardResult=bf2oe_ai_session::NotRetired;
        if(!std::strcmp(argv[1],"still-loaded"))mapPresent=true;
        if(!std::strcmp(argv[1],"query-unknown"))queryUnknown=true;
        if(!std::strcmp(argv[1],"release-failed"))nativeRelease=false;
    }
    Word storage[2]={bound,0};
    struct Owner { unsigned char pad[8]; Word* p; } owner={{0},storage};
    check(BF2OE_AiNativeCleanupShim(&owner,nullptr)==0x7b,"native cleanup result preserved");
    check(guardCount==1&&cleanupCount==1,"gate precedes real native cleanup");
    FARPROC deinitAdapted=observe_procedure(module,"deinitDll",reinterpret_cast<FARPROC>(uintptr_t(bound+0x24630)),reinterpret_cast<void*>(0x54cdc2));
    state.deinit=real_deinit; // substitute executable fixture at the verified export address.
    typedef void (__cdecl* Deinit)();
    reinterpret_cast<Deinit>(deinitAdapted)();
    check(guardCount==2&&deinitCount==1&&lastError==77,"real deinit once after idempotent guard");
    check(observe_free_library(reinterpret_cast<HMODULE>(0x111000),reinterpret_cast<void*>(0x1111))==nativeRelease,"unrelated FreeLibrary returned");
    check(absenceCount==0,"unrelated FreeLibrary cannot issue receipt");
    const BOOL released=observe_free_library(module,reinterpret_cast<void*>(0x54cdd2));
    check(released&&absenceCount==1&&!bound&&lastError==88,"native absence and last-error receipt");
    check(!state.initModule&&!state.init,"old init identity cleared");
    std::puts("PASS actual native receipt logic: configuration, scope, init, gate, absence, error preservation");
}
