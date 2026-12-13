#include "ai_product_runtime.hpp"
#include "../core/ai_product_coordinator.hpp"
#include "../core/ai_product_event_json.hpp"
#include "../hook-install/ai_native_hook_install.hpp"
#include "../native-receipts/ai_native_receipts.hpp"
#include <new>
#include <intrin.h>
#pragma intrinsic(_InterlockedCompareExchange)
#pragma intrinsic(_InterlockedExchange)
#if !defined(_MSC_VER) || !defined(_M_IX86)
#error Product runtime must be linked into the MSVC x86 main-image payload.
#endif
namespace bf2oe_ai_product {
namespace {
struct Operations {
#define API(name) decltype(&::name) name;
    API(AcquireSRWLockExclusive) API(ReleaseSRWLockExclusive) API(GetModuleHandleExW)
    API(FreeLibrary) API(GetLastError) API(SetLastError) API(OpenProcess)
    API(GetProcessId) API(GetProcessTimes) API(GetCurrentProcess) API(GetCurrentProcessId)
    API(WaitForSingleObject) API(CloseHandle) API(CreateNamedPipeW) API(ConnectNamedPipe)
    API(DisconnectNamedPipe) API(GetNamedPipeClientProcessId) API(GetNamedPipeServerProcessId)
    API(CreateFileW) API(ReadFile) API(WriteFile) API(CreateThread) API(CreateEventW)
    API(SetEvent) API(FlushFileBuffers) API(CreateProcessW) API(OutputDebugStringA) API(VirtualAlloc)
    API(VirtualFree) API(VirtualQuery) API(VirtualProtect) API(FlushInstructionCache)
#undef API
};
Operations ops;
SRWLOCK engineGate=SRWLOCK_INIT, lifetimeGate=SRWLOCK_INIT;
struct Platform {
    void lock() noexcept{ops.AcquireSRWLockExclusive(&lifetimeGate);}
    void unlock() noexcept{ops.ReleaseSRWLockExclusive(&lifetimeGate);}
    void engine_lock() noexcept{ops.AcquireSRWLockExclusive(&engineGate);}
    void engine_unlock() noexcept{ops.ReleaseSRWLockExclusive(&engineGate);}
    RetainResult retain_from_address(Word at) noexcept {
        HMODULE h=nullptr;const BOOL okay=ops.GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(at),&h);
        return RetainResult{reinterpret_cast<Word>(h),okay?0u:ops.GetLastError(),okay!=FALSE};
    }
    ReleaseResult release_module(Word h) noexcept {const BOOL okay=ops.FreeLibrary(reinterpret_cast<HMODULE>(h));return ReleaseResult{okay?0u:ops.GetLastError(),okay!=FALSE};}
    bool identity(HANDLE h,Word pid,Id creation,bool mustLive) noexcept {
        FILETIME c{},e{},k{},u{};
        if(ops.GetProcessId(h)!=pid||!ops.GetProcessTimes(h,&c,&e,&k,&u)||!same(Id{c.dwLowDateTime,c.dwHighDateTime},creation))return false;
        return !mustLive||ops.WaitForSingleObject(h,0)==WAIT_TIMEOUT;
    }
    Word open_owner(Word pid,Id creation) noexcept {
        HANDLE h=ops.OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(!h)return 0;
        if(!identity(h,pid,creation,true)){ops.CloseHandle(h);return 0;}
        return reinterpret_cast<Word>(h);
    }
    bool owner_exited(Word h,Word pid,Id creation) noexcept {
        HANDLE handle=reinterpret_cast<HANDLE>(h);return identity(handle,pid,creation,false)&&ops.WaitForSingleObject(handle,0)==WAIT_OBJECT_0;
    }
    bool close_owner(Word h) noexcept{return ops.CloseHandle(reinterpret_cast<HANDLE>(h))!=FALSE;}
};
Platform platform;
__declspec(align(8)) BYTE productStorage[sizeof(Product<Platform>)];
Product<Platform>* product=nullptr;
LaunchConfig config;
Word imageBase=0,targetPid=0,watcherPid=0;
Id targetCreation{},watcherCreation{};
HANDLE watcherHandle=nullptr,eventWake=nullptr,commandHandle=INVALID_HANDLE_VALUE;
volatile LONG initialized=0,controllerLossReported=0;
void wake() noexcept {if(eventWake)ops.SetEvent(eventWake);}
void fault(const char* message) noexcept {if(ops.OutputDebugStringA)ops.OutputDebugStringA(message);__fastfail(7);}
void __cdecl on_lifecycle_event(void*,Word type) {
    if(!config.log)return;
    switch(type) {
    case 2:config.log("AI native lifecycle event id=2 (process exit) observed before transition",0);break;
    case 3:config.log("AI native lifecycle event id=3 observed before transition",0);break;
    case 4:config.log("AI native lifecycle event id=4 observed before transition",0);break;
    case 7:config.log("AI native lifecycle event id=7 observed before transition",0);break;
    case 8:config.log("AI native lifecycle event id=8 observed before transition",0);break;
    case 12:config.log("AI native lifecycle event id=12 observed before transition",0);break;
    case 13:config.log("AI native lifecycle event id=13 observed before transition",0);break;
    case 14:config.log("AI native lifecycle event id=14 observed before transition",0);break;
    case 17:config.log("AI native lifecycle event id=17 observed before transition",0);break;
    default:config.log("AI native lifecycle event id=unknown observed before transition",type);break;
    }
}
Word __cdecl on_request(void*,Word reason,StopToken* out) {
    if(config.log) {
        if(reason==1)config.log("AI transition request source=native menu lifecycle reason=1",0);
        else if(reason==2)config.log("AI transition request source=native process exit reason=2",0);
        else if(reason==3)config.log("AI transition request source=native server rotation reason=3",0);
        else config.log("AI transition request source=native reason=unknown",reason);
    }
    const Word v=product->request_transition(reason,*out);
    if(config.log) {
        if(v==0)config.log("AI transition result=STOP pending; retaining owner cleanup barrier",0);
        else if(v==1)config.log("AI transition result=granted after native guard",0);
        else if(v==2)config.log("AI transition result=no active session",0);
        else config.log("AI transition result=failure; owner debt remains protected",0);
    }
    wake();return v;
}
Word __cdecl on_poll(void*,const StopToken* in,StopToken* out){return product->poll_transition(*in,*out);}
void __cdecl on_allowed(void*,const StopToken* in,Word reason){product->allowed(*in,reason);}
void __cdecl on_load(void*,void* server){
    const Word game=*reinterpret_cast<const Word*>(imageBase+0x59ef80);
    product->load_succeeded(reinterpret_cast<Word>(server),game);
}
void __cdecl on_load_failed(void*,void*){product->load_failed();}
void __cdecl on_tick(void*,void* app,void* server,void* game){
    // Adapter validated class/fields before callback. Revalidate in this owner
    // callback too; engine-thread execution plus shared gate closes IPC races.
    const BYTE* a=static_cast<const BYTE*>(app);const BYTE* s=static_cast<const BYTE*>(server);const BYTE* g=static_cast<const BYTE*>(game);
    const bool okay=a&&s&&g&&a[0x48]==0&&*reinterpret_cast<const Word*>(s)==imageBase+0x4a9e38&&
        *reinterpret_cast<const Word*>(g)==imageBase+0x4aa9e8&&*reinterpret_cast<const Word*>(s+0x100)==2&&g[0x38]!=0&&
        *reinterpret_cast<const Word*>(imageBase+0x59e348)==reinterpret_cast<Word>(server)&&
        *reinterpret_cast<const Word*>(imageBase+0x59ef80)==reinterpret_cast<Word>(game);
    product->safe_tick(reinterpret_cast<Word>(server),reinterpret_cast<Word>(game),okay);wake();
}
Word __cdecl bound_module(void*){return product->snapshot().moduleBase;}
Word __cdecl init_result(void*,Word base,Word okay){return product->native_init_result(base,okay!=0);}
Word __cdecl before_cleanup(void*,Word base){
    const Snapshot before=product->snapshot();
    const Word status=product->before_native_cleanup(base);
    if(config.log&&!zero(before.session.nonce)) {
        if(status==NotQuiescent)config.log("AI STOP source=native module cleanup guard; unload deferred until owner retirement proof",0);
        else if(status==Ok)config.log("AI native module cleanup guard allowed after stop/retirement proof",0);
        else config.log("AI native module cleanup guard failed; owner debt remains protected",0);
    }
    wake();return status;
}
Word __cdecl module_absent(void*,Word base){
    const Word status=product->native_module_absent(base);
    // Product's owner gate has been released before acquiring route lock.
    if(status==Ok&&config.clearRoute)config.clearRoute(base);
    return status;
}
void __cdecl receipt_fault(void*,Word stage,Word module,Word error){
    if(config.faultNotice)config.faultNotice(stage,module,error);
    fault("BF2OE AI unsupported direct cleanup/lifecycle proof violation: terminating before UAF; NOT a successful map transition\n");
}
bool __cdecl cleanup_configure(void*,Word trampoline){return bf2oe_ai_receipts::configure_native_receipts_cleanup(reinterpret_cast<bf2oe_ai_receipts::OriginalAiCleanup>(trampoline));}
void __cdecl cleanup_reset(void*){bf2oe_ai_receipts::reset_native_receipts_cleanup_before_publish();}
bool watcher_live() noexcept{return watcherHandle&&platform.identity(watcherHandle,watcherPid,watcherCreation,true);}
void stop_after_controller_loss() noexcept {
    if(_InterlockedCompareExchange(&controllerLossReported,1,0)==0&&config.log) {
        config.log("AI STOP source=native watcher identity loss; automatic AI unavailable; owner debt retained",0);
    }
    StopToken ignored{};product->request_transition(1,ignored);
}
DWORD WINAPI commands(void*) {
    // One server thread for the whole process. No remote thread per call/job.
    for(;;) {
        const BOOL connected=ops.ConnectNamedPipe(commandHandle,nullptr);
        if(!connected&&ops.GetLastError()!=ERROR_PIPE_CONNECTED){stop_after_controller_loss();return 1;}
        ULONG peer=0;Command request{};Response response{};DWORD read=0,written=0;
        const bool identified=ops.GetNamedPipeClientProcessId(commandHandle,&peer)&&peer!=0;
        if(identified&&ops.ReadFile(commandHandle,&request,sizeof(request),&read,nullptr)&&read==sizeof(request)) {
            // The pipe is local-only with the process token's default DACL.
            // Lane/owner children may read a consistent Snapshot without
            // mutation authority; every mutating op is watcher-PID restricted.
            const bool authorizedMutation=request.w[3]==SnapshotOp||(watcher_live()&&peer==watcherPid);
            if(request.w[3]==StopOp&&authorizedMutation&&request.w[0]==CommandMagic&&
                request.w[1]==CommandVersion&&request.w[2]==CommandBytes&&config.log)
                config.log("AI STOP source=authenticated watcher StopOp; see Python session log for initiating failure or native event",0);
            if(!authorizedMutation)request.w[0]=0;
            product->command(request,response,targetPid,targetCreation);
            // Response contains one lock-copied Snapshot, never naked RPM data.
            if(ops.WriteFile(commandHandle,&response,sizeof(response),&written,nullptr)&&written==sizeof(response))
                ops.FlushFileBuffers(commandHandle); // only background server waits for client read
            wake();
        }
        ops.DisconnectNamedPipe(commandHandle);
        // Controller loss closes admission but leaves the read-only endpoint
        // available to original owner STOP/drain; never disable their guard.
        if(!watcher_live())stop_after_controller_loss();
    }
}
DWORD WINAPI events(void*) {
    for(;;) {
        if(!watcher_live()){stop_after_controller_loss();return 1;}
        Event event{};
        if(product->peek_event(event)) {
            char json[1024];const Word count=serialize_event(event,targetPid,targetCreation,json,sizeof(json));
            if(!count)fault("BF2OE AI lifecycle event framing failed\n");
            HANDLE pipe=ops.CreateFileW(config.eventPipe,GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(pipe!=INVALID_HANDLE_VALUE) {
                ULONG server=0;DWORD written=0;
                const bool okay=ops.GetNamedPipeServerProcessId(pipe,&server)&&server==watcherPid&&
                    ops.WriteFile(pipe,json,count,&written,nullptr)&&written==count;
                ops.CloseHandle(pipe);if(okay){
                    if(config.log)config.log(event.type==EventReady?
                        "AI MapReady event delivered; session reference/workers not implied":event.type==EventStop?
                        "AI STOP event delivered; awaiting actual owner retirement and lease release":
                        "AI lease-release receipt delivered; native continuation remains separately arbitrated",event.snapshot.platformError);
                    product->acknowledge_event(event);continue;
                }
            }
        }
        // Event retry/health timer is background-only. Engine thread only queues.
        ops.WaitForSingleObject(eventWake,100);
    }
}
bool resolve_operations(HMODULE kernel,Resolve resolve) noexcept {
#define RESOLVE(name) ops.name=reinterpret_cast<decltype(ops.name)>(resolve(kernel,#name));if(!ops.name)return false;
    RESOLVE(AcquireSRWLockExclusive) RESOLVE(ReleaseSRWLockExclusive) RESOLVE(GetModuleHandleExW)
    RESOLVE(FreeLibrary) RESOLVE(GetLastError) RESOLVE(SetLastError) RESOLVE(OpenProcess)
    RESOLVE(GetProcessId) RESOLVE(GetProcessTimes) RESOLVE(GetCurrentProcess) RESOLVE(GetCurrentProcessId)
    RESOLVE(WaitForSingleObject) RESOLVE(CloseHandle) RESOLVE(CreateNamedPipeW) RESOLVE(ConnectNamedPipe)
    RESOLVE(DisconnectNamedPipe) RESOLVE(GetNamedPipeClientProcessId) RESOLVE(GetNamedPipeServerProcessId)
    RESOLVE(CreateFileW) RESOLVE(ReadFile) RESOLVE(WriteFile) RESOLVE(CreateThread) RESOLVE(CreateEventW)
    RESOLVE(SetEvent) RESOLVE(FlushFileBuffers) RESOLVE(CreateProcessW) RESOLVE(OutputDebugStringA) RESOLVE(VirtualAlloc)
    RESOLVE(VirtualFree) RESOLVE(VirtualQuery) RESOLVE(VirtualProtect) RESOLVE(FlushInstructionCache)
#undef RESOLVE
    return true;
}
}
bool prepare_runtime(HMODULE main,HMODULE kernel,Resolve resolve,const LaunchConfig& launch) noexcept {
    if(_InterlockedCompareExchange(&initialized,1,0)!=0)return initialized==2;
    if(!main||!kernel||!resolve||!launch.launcher||!launch.commandLine||!launch.directory||!launch.eventPipe||!launch.commandPipe||!launch.log||!launch.clearRoute||!launch.faultNotice||
        !resolve_operations(kernel,resolve))return false;
    config=launch;imageBase=reinterpret_cast<Word>(main);targetPid=ops.GetCurrentProcessId();
    FILETIME c{},e{},k{},u{};if(!ops.GetProcessTimes(ops.GetCurrentProcess(),&c,&e,&k,&u))return false;
    targetCreation=Id{c.dwLowDateTime,c.dwHighDateTime};
    product=::new(productStorage) Product<Platform>(platform);
    bf2oe_ai_transition::NativeCallbacks callbacks={sizeof(callbacks),1,nullptr,on_request,on_poll,on_allowed,on_load,on_load_failed,on_tick,on_lifecycle_event};
    bf2oe_ai_receipts::NativeReceiptCallbacks receipts={sizeof(receipts),1,nullptr,bound_module,init_result,before_cleanup,module_absent,receipt_fault};
    bf2oe_ai_receipts::NativeReceiptOperations rops={ops.FreeLibrary,ops.GetModuleHandleExW,ops.GetLastError,ops.SetLastError};
    if(!bf2oe_ai_receipts::configure_native_receipts(receipts,rops,imageBase))return false;
    bf2oe_ai_transition::InstallOperations install={ops.VirtualAlloc,ops.VirtualFree,ops.VirtualProtect,ops.VirtualQuery,ops.FlushInstructionCache,ops.GetCurrentProcess,ops.GetLastError};
    bf2oe_ai_transition::FinalBuildIdentity build{};
    if(!bf2oe_ai_transition::read_final_build_identity(build))return false;
    bf2oe_ai_transition::CleanupHookBinding cleanup={reinterpret_cast<Word>(&BF2OE_AiNativeCleanupShim),nullptr,cleanup_configure,cleanup_reset};
    const auto report=bf2oe_ai_transition::install_native_hooks(install,build,callbacks,cleanup,imageBase);
    if(report.outcome!=bf2oe_ai_hook_install::Installed)return false;
    eventWake=ops.CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!eventWake)return false;
    commandHandle=ops.CreateNamedPipeW(config.commandPipe,PIPE_ACCESS_DUPLEX|FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_REJECT_REMOTE_CLIENTS,1,128,128,0,nullptr);
    if(commandHandle==INVALID_HANDLE_VALUE)return false;
    return true;
}
bool start_controller() noexcept {
    // Called once, ONLY after the GetProcAddress/FreeLibrary observer IAT
    // transaction completed and the async bridge identity has passed all
    // pre-load checks. Repeated eligible loads reuse the live controller.
    if(initialized==2)return watcher_live();
    if(initialized!=1||!product||!eventWake||commandHandle==INVALID_HANDLE_VALUE)return false;
    FILETIME c{},e{},k{},u{};
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    if(!ops.CreateProcessW(config.launcher,config.commandLine,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,config.directory,&si,&pi))return false;
    watcherHandle=pi.hProcess;watcherPid=pi.dwProcessId;ops.CloseHandle(pi.hThread);
    if(!ops.GetProcessTimes(watcherHandle,&c,&e,&k,&u))return false;
    watcherCreation=Id{c.dwLowDateTime,c.dwHighDateTime};
    HANDLE commandThread=ops.CreateThread(nullptr,0,commands,nullptr,0,nullptr);
    if(!commandThread)return false;ops.CloseHandle(commandThread);
    HANDLE eventThread=ops.CreateThread(nullptr,0,events,nullptr,0,nullptr);
    if(!eventThread)return false;ops.CloseHandle(eventThread);
    _InterlockedExchange(&initialized,2);
    config.log("AI watcher process created; awaiting actual MapReady/lease/lane admission, not yet running AI",0);
    return true;
}
}
extern "C" bf2oe_ai_session::Word BF2OEAiSessionBindVerified(bf2oe_ai_session::Word version,bf2oe_ai_session::Word base,
    bf2oe_ai_session::Word bytes,bf2oe_ai_session::Word anchor,bf2oe_ai_session::ModuleToken* out) noexcept {
    using namespace bf2oe_ai_product;
    if(version!=AbiVersion||!out||!product||initialized!=2)return InvalidInput;
    return product->bind_verified(base,bytes,anchor,*out);
}
extern "C" bf2oe_ai_session::Word BF2OEAiSessionSnapshot(bf2oe_ai_session::Word version,
    bf2oe_ai_session::Word bytes,bf2oe_ai_session::Snapshot* out) noexcept {
    using namespace bf2oe_ai_product;
    if(version!=AbiVersion||bytes!=sizeof(Snapshot)||!out||!product)return InvalidInput;
    *out=product->snapshot();return Ok;
}
