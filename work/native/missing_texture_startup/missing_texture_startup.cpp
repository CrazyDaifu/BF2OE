#include "missing_texture_startup.hpp"
#include "../../../lens-mvp/source/swim_entry_holster_render.hpp"
#include "../../../lens-mvp/source/ads_sight_protocol.hpp"
#include "../../../lens-mvp/source/lens_effect_policy.hpp"
#include <intrin.h>
#include <new>
#include "ai_route.hpp"
#include "ai_trajectory.hpp"
#include "ai_flashbang_name.hpp"
#include "ai-product/native/ai_product_runtime.hpp"
#include "ai-product/native-receipts/ai_native_receipts.hpp"
extern "C" FARPROC WINAPI MissingTextureObserveProcedure(HMODULE,LPCSTR);
extern "C" BOOL WINAPI MissingTextureObserveFreeLibrary(HMODULE);
#include "lens_renderer_identity.hpp"
#include "audio_route.hpp"
#include "swim_audio_filter.hpp"
#include "hud_product_exit_codes.hpp"
#include "frame_wait.hpp"
#include "../particle_gas/renderer_hooks.hpp"

extern "C" void __cdecl BF2OEGasMutationBegin();
extern "C" void __cdecl BF2OEGasMutationEnd();
extern "C" void __cdecl BF2OEGasRendererState(void*,DWORD);
extern "C" volatile unsigned int FarBotCollisionOwnerThread;

#pragma intrinsic(_InterlockedCompareExchange)
#pragma intrinsic(_InterlockedExchange)
#pragma intrinsic(_ReturnAddress)

extern "C" int __cdecl BF2OESwimAudioFilterMix(float amount,void* death,float deathAmount,void* breath){
    return bf2oe_swim_audio_filter::mix(amount,death,deathAmount,breath);
}


namespace bf2oe_missing_texture_startup {
using GetModuleHandleAFn=decltype(&::GetModuleHandleA);
using GetProcAddressFn=decltype(&::GetProcAddress);
using LoadLibraryAFn=decltype(&::LoadLibraryA);
using LoadLibraryExAFn=decltype(&::LoadLibraryExA);
using LoadLibraryWFn=decltype(&::LoadLibraryW);
using SetLastErrorFn=decltype(&::SetLastError);
using CreateDirectoryWFn=decltype(&::CreateDirectoryW);
using GetFileAttributesWFn=decltype(&::GetFileAttributesW);
using LensInitializeFn=decltype(&::BF2OELensMVPInitialize);
using SwimEntryInitializeFn=DWORD (__cdecl*)(HMODULE,bf2oe_swim_entry::Read);
using AdsSightInitializeFn=bf2oe_ads_sight::Lookup (__cdecl*)(HMODULE,HMODULE,bf2oe_ads_sight::Read);
extern "C" DWORD __cdecl BF2OEAdsSightRequested();
extern "C" int __cdecl BF2OEAdsSightRead(bf2oe_ads_sight::Owner*,unsigned);
extern "C" void __cdecl BF2OEAdsSightBind(void*,bf2oe_ads_sight::Lookup);

// Published addresses and core API storage belong to the permanent main image.
// No constructor, heap object, TLS state, imported API or DLL owner is needed.
struct Context {
    bf2oe_missing_texture::PlatformOps platform;
    HMODULE mainModule;
    GetModuleHandleAFn module;
    GetProcAddressFn procedure;
    LoadLibraryAFn originalLoadA;
    LoadLibraryExAFn originalLoadExA;
    SetLastErrorFn setLastError;
    LoadLibraryWFn loadLibraryW;
    CreateDirectoryWFn createDirectoryW;
    GetFileAttributesWFn getFileAttributesW;
    HMODULE lensModule; // A normal LoadLibrary reference, retained until process exit.
    LensInitializeFn lensInitialize;
    bf2oe_ai_route::Operations ai;
    bf2oe_ai_route::State aiState;
    bf2oe_audio_route::State audioState;
};
static Context context;
using RendererVirtualQueryFn=decltype(&::VirtualQuery);
static RendererVirtualQueryFn rendererVirtualQuery;
bool rendererReadRange(void* module,const void* address,bf2oe_renderer_image::U32 bytes) {
    if(!module||!address||!bytes||!rendererVirtualQuery)return false;
    const DWORD first=reinterpret_cast<DWORD>(address);
    if(bytes>0xffffffffu-first)return false;
    const DWORD end=first+bytes;
    DWORD cursor=first;
    while(cursor<end) {
        MEMORY_BASIC_INFORMATION region={};
        if(rendererVirtualQuery(reinterpret_cast<const void*>(cursor),&region,sizeof(region))!=sizeof(region))return false;
        const DWORD regionBase=reinterpret_cast<DWORD>(region.BaseAddress);
        if(region.AllocationBase!=module||region.Type!=MEM_IMAGE||region.State!=MEM_COMMIT||
           (region.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!region.RegionSize||region.RegionSize>0xffffffffu-regionBase)return false;
        const DWORD protection=region.Protect&0xffu;
        if(protection!=PAGE_READONLY&&protection!=PAGE_READWRITE&&protection!=PAGE_WRITECOPY&&
           protection!=PAGE_EXECUTE_READ&&protection!=PAGE_EXECUTE_READWRITE&&protection!=PAGE_EXECUTE_WRITECOPY)return false;
        const DWORD next=regionBase+static_cast<DWORD>(region.RegionSize);
        if(next<=cursor)return false;
        cursor=next<end?next:end;
    }
    return true;
}
static volatile LONG startupPhase; // 0=cold, 1=entering, 2=ready, 3=failed.
static volatile LONG lensFailureReported;
static WCHAR lensPath[32768],startupLogPath[32768],aiPath[32768],aiFallbackPath[32768];
static bool aiAsyncModuleLoadEntered,aiAsyncFallbackAttempted,aiAsyncFallbackActive,aiAsyncFallbackFailureReported;
static DWORD aiAsyncFallbackError;
static SRWLOCK startupLogLock=SRWLOCK_INIT;
static SRWLOCK aiRouteLock=SRWLOCK_INIT;
static SRWLOCK audioRouteLock=SRWLOCK_INIT;
static volatile LONG audioReportedState=-1,audioReportedError;
static bool range(DWORD size,DWORD at,DWORD bytes) {
    return at<=size && bytes<=size-at;
}
static bool nameAt(const BYTE* base,DWORD size,DWORD at,const char* wanted,bool fold) {
    for(DWORD i=0;i<64;++i) {
        if(!range(size,at+i,1))return false;
        unsigned char a=base[at+i],b=static_cast<unsigned char>(wanted[i]);
        if(fold) {
            if(a>='A'&&a<='Z')a=static_cast<unsigned char>(a+('a'-'A'));
            if(b>='A'&&b<='Z')b=static_cast<unsigned char>(b+('a'-'A'));
        }
        if(a!=b)return false;
        if(!b)return true;
    }
    return false;
}
static DWORD* kernelSlot(BYTE* base,const IMAGE_NT_HEADERS32* nt,const char* wanted) {
    const DWORD size=nt->OptionalHeader.SizeOfImage;
    const auto& directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if(directory.Size<sizeof(IMAGE_IMPORT_DESCRIPTOR) ||
       !range(size,directory.VirtualAddress,directory.Size))return nullptr;
    DWORD available=directory.Size/sizeof(IMAGE_IMPORT_DESCRIPTOR);
    if(available>128)available=128;
    auto* descriptor=reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base+directory.VirtualAddress);
    for(DWORD i=0;i<available;++i) {
        if(!descriptor[i].Name)break;
        if(!nameAt(base,size,descriptor[i].Name,"KERNEL32.dll",true))continue;
        if(!descriptor[i].OriginalFirstThunk || !descriptor[i].FirstThunk)return nullptr;
        for(DWORD j=0;j<2048;++j) {
            const DWORD source=descriptor[i].OriginalFirstThunk+j*4;
            const DWORD slot=descriptor[i].FirstThunk+j*4;
            if(!range(size,source,4)||!range(size,slot,4))return nullptr;
            const DWORD item=*reinterpret_cast<const DWORD*>(base+source);
            if(!item)return nullptr;
            if(item&IMAGE_ORDINAL_FLAG32)continue;
            if(!range(size,item,3))return nullptr;
            if(nameAt(base,size,item+2,wanted,false))return reinterpret_cast<DWORD*>(base+slot);
        }
        return nullptr;
    }
    return nullptr;
}
static const IMAGE_NT_HEADERS32* checkedMain(BYTE* base) {
    if(!base)return nullptr;
    auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<sizeof(IMAGE_DOS_HEADER) ||
       dos->e_lfanew>0x1000-sizeof(IMAGE_NT_HEADERS32))return nullptr;
    auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
       nt->OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_IMPORT ||
       nt->OptionalHeader.SizeOfImage<0x47F1BC)return nullptr;
    static const BYTE prefix[16]={0x55,0x8B,0xEC,0x6A,0x30,0xE8,0x76,0,0,0,0x83,0xC4,4,0x85,0xC0,0x74};
    for(DWORD i=0;i<16;++i)if(base[0x2C50+i]!=prefix[i])return nullptr;
    return nt;
}
static bool resolvePlatform(HMODULE kernel,HMODULE user) {
    context.platform.size=sizeof(context.platform);
#define BF2OE_RESOLVE_KERNEL(name) \
    context.platform.name=reinterpret_cast<decltype(context.platform.name)>(context.procedure(kernel,#name)); \
    if(!context.platform.name)return false
    BF2OE_RESOLVE_KERNEL(GetModuleFileNameW);
    BF2OE_RESOLVE_KERNEL(GetCurrentProcessId);
    BF2OE_RESOLVE_KERNEL(GetLastError);
    BF2OE_RESOLVE_KERNEL(GetCurrentProcess);
    BF2OE_RESOLVE_KERNEL(CreateFileW);
    BF2OE_RESOLVE_KERNEL(WriteFile);
    BF2OE_RESOLVE_KERNEL(CloseHandle);
    BF2OE_RESOLVE_KERNEL(LockFileEx);
    BF2OE_RESOLVE_KERNEL(UnlockFileEx);
    BF2OE_RESOLVE_KERNEL(SetFilePointerEx);
    BF2OE_RESOLVE_KERNEL(SetEndOfFile);
    BF2OE_RESOLVE_KERNEL(AcquireSRWLockExclusive);
    BF2OE_RESOLVE_KERNEL(ReleaseSRWLockExclusive);
    BF2OE_RESOLVE_KERNEL(GetProcessHeap);
    BF2OE_RESOLVE_KERNEL(HeapAlloc);
    BF2OE_RESOLVE_KERNEL(HeapFree);
    BF2OE_RESOLVE_KERNEL(MultiByteToWideChar);
    BF2OE_RESOLVE_KERNEL(CreateThread);
    BF2OE_RESOLVE_KERNEL(OutputDebugStringA);
    BF2OE_RESOLVE_KERNEL(VirtualAlloc);
    BF2OE_RESOLVE_KERNEL(VirtualFree);
    BF2OE_RESOLVE_KERNEL(VirtualProtect);
    BF2OE_RESOLVE_KERNEL(FlushInstructionCache);
#undef BF2OE_RESOLVE_KERNEL
    context.platform.MessageBoxW=reinterpret_cast<decltype(context.platform.MessageBoxW)>(context.procedure(user,"MessageBoxW"));
    context.setLastError=reinterpret_cast<SetLastErrorFn>(context.procedure(kernel,"SetLastError"));
    context.createDirectoryW=reinterpret_cast<CreateDirectoryWFn>(context.procedure(kernel,"CreateDirectoryW"));
    context.getFileAttributesW=reinterpret_cast<GetFileAttributesWFn>(context.procedure(kernel,"GetFileAttributesW"));
    return context.platform.MessageBoxW&&context.setLastError&&context.createDirectoryW&&context.getFileAttributesW;
}
static DWORD errorOr(DWORD fallback) {
    const DWORD error=context.platform.GetLastError();return error?error:fallback;
}
static bool resolveAI(HMODULE kernel) {
    if(!BF2OEDynamicCrosshairEnabled()&&!BF2OEAIEnhancementEnabled()&&!BF2OELensComponentFlags()&&!BF2OEAudioEnhancementEnabled())return true;
    auto& ai=context.ai;
    ai.createFile=context.platform.CreateFileW;
    ai.closeHandle=context.platform.CloseHandle;
    ai.moduleFilename=context.platform.GetModuleFileNameW;
    ai.processId=context.platform.GetCurrentProcessId;
    ai.getError=context.platform.GetLastError;
    ai.setError=context.setLastError;
    ai.procedure=context.procedure;
#define BF2OE_AI_API(member,name) \
    ai.member=reinterpret_cast<decltype(ai.member)>(context.procedure(kernel,#name)); \
    if(!ai.member)return false
    BF2OE_AI_API(readFile,ReadFile);
    BF2OE_AI_API(fileInformation,GetFileInformationByHandle);
    BF2OE_AI_API(snapshot,CreateToolhelp32Snapshot);
    BF2OE_AI_API(moduleFirst,Module32FirstW);
    BF2OE_AI_API(moduleNext,Module32NextW);
    BF2OE_AI_API(compareOrdinal,CompareStringOrdinal);
    BF2OE_AI_API(loadW,LoadLibraryW);
    BF2OE_AI_API(loadExW,LoadLibraryExW);
    BF2OE_AI_API(freeLibrary,FreeLibrary);
    // Optional for V022. Async004E refuses if this dynamic API is unavailable.
    ai.moduleHandleEx=reinterpret_cast<decltype(ai.moduleHandleEx)>(context.procedure(kernel,"GetModuleHandleExW"));
#undef BF2OE_AI_API
    ai.configOperations.query=reinterpret_cast<decltype(ai.configOperations.query)>(context.procedure(kernel,"VirtualQuery"));
    ai.configOperations.protect=context.platform.VirtualProtect;
    ai.configOperations.flush=context.platform.FlushInstructionCache;
    ai.configOperations.process=context.platform.GetCurrentProcess;
    ai.configOperations.error=context.platform.GetLastError;
    if(!ai.configOperations.query)return false;
    return true;
}
using GetSystemTimeAsFileTimeFn=VOID(WINAPI*)(LPFILETIME);
using FileTimeToSystemTimeFn=BOOL(WINAPI*)(const FILETIME*,LPSYSTEMTIME);
static void appendText(char* output,DWORD& count,DWORD capacity,const char* value) {
    if(!value)return;
    while(*value&&count+1<capacity)output[count++]=*value++;
}
static void appendNumber(char* output,DWORD& count,DWORD capacity,DWORD value,DWORD width=1) {
    char digits[10];DWORD used=0;
    do{digits[used++]=static_cast<char>('0'+value%10);value/=10;}while(value&&used<sizeof digits);
    while(width>used&&count+1<capacity){output[count++]='0';--width;}
    while(used&&count+1<capacity)output[count++]=digits[--used];
}
static void appendUtc(char* output,DWORD& count,DWORD capacity) {
    HMODULE kernel=context.module?context.module("kernel32.dll"):nullptr;
    auto get=reinterpret_cast<GetSystemTimeAsFileTimeFn>(kernel&&context.procedure?context.procedure(kernel,"GetSystemTimeAsFileTime"):nullptr);
    auto convert=reinterpret_cast<FileTimeToSystemTimeFn>(kernel&&context.procedure?context.procedure(kernel,"FileTimeToSystemTime"):nullptr);
    FILETIME now={};SYSTEMTIME utc={};
    if(!get||!convert){appendText(output,count,capacity,"unavailable");return;}
    get(&now);
    if(!convert(&now,&utc)){appendText(output,count,capacity,"unavailable");return;}
    appendNumber(output,count,capacity,utc.wYear,4);if(count+1<capacity)output[count++]='-';
    appendNumber(output,count,capacity,utc.wMonth,2);if(count+1<capacity)output[count++]='-';
    appendNumber(output,count,capacity,utc.wDay,2);if(count+1<capacity)output[count++]='T';
    appendNumber(output,count,capacity,utc.wHour,2);if(count+1<capacity)output[count++]=':';
    appendNumber(output,count,capacity,utc.wMinute,2);if(count+1<capacity)output[count++]=':';
    appendNumber(output,count,capacity,utc.wSecond,2);if(count+1<capacity)output[count++]='.';
    appendNumber(output,count,capacity,utc.wMilliseconds,3);appendText(output,count,capacity,"Z");
}
static DWORD formatDiagnostic(char* output,DWORD capacity,const char* stage,const char* valueName,DWORD value,DWORD childPid) {
    DWORD count=0;appendText(output,count,capacity,"BF2OE native startup: utc=");appendUtc(output,count,capacity);
    appendText(output,count,capacity," pid=");appendNumber(output,count,capacity,context.platform.GetCurrentProcessId?context.platform.GetCurrentProcessId():0);
    appendText(output,count,capacity," stage=");appendText(output,count,capacity,stage);
    if(childPid){appendText(output,count,capacity," child_pid=");appendNumber(output,count,capacity,childPid);}
    if(valueName){appendText(output,count,capacity," ");appendText(output,count,capacity,valueName);appendText(output,count,capacity,"=");appendNumber(output,count,capacity,value);}
    if(count+2<capacity){output[count++]='\r';output[count++]='\n';}
    output[count]=0;return count;
}
static void debugDiagnostic(const char* stage,const char* valueName,DWORD value,DWORD childPid) {
    char text[768];formatDiagnostic(text,sizeof text,stage,valueName,value,childPid);context.platform.OutputDebugStringA(text);
}
static void diagnosticRecord(const char* stage,const char* valueName,DWORD value,DWORD childPid) {
    char text[768];const DWORD count=formatDiagnostic(text,sizeof text,stage,valueName,value,childPid);
    context.platform.OutputDebugStringA(text);
    if(!startupLogPath[0])return;
    context.platform.AcquireSRWLockExclusive(&startupLogLock);
    HANDLE file=context.platform.CreateFileW(startupLogPath,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
        nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) {
        const DWORD error=context.platform.GetLastError();
        debugDiagnostic("diagnostic-log-open-failed","win32_error",error,0);
        context.platform.ReleaseSRWLockExclusive(&startupLogLock);return;
    }
    DWORD written=0;const BOOL okay=context.platform.WriteFile(file,text,count,&written,nullptr);
    const DWORD writeError=!okay?context.platform.GetLastError():(written==count?ERROR_SUCCESS:ERROR_WRITE_FAULT);
    const BOOL closed=context.platform.CloseHandle(file);
    const DWORD closeError=closed?ERROR_SUCCESS:context.platform.GetLastError();
    if(writeError)debugDiagnostic("diagnostic-log-write-failed","win32_error",writeError,0);
    else if(closeError)debugDiagnostic("diagnostic-log-close-failed","win32_error",closeError,0);
    context.platform.ReleaseSRWLockExclusive(&startupLogLock);
}
static void diagnostic(const char* stage,DWORD error) {diagnosticRecord(stage,"win32_error",error,0);}
static void diagnosticChildExit(DWORD childPid,DWORD exitCode,bool logUnavailable) {
    diagnosticRecord(logUnavailable?"HUD product stage=child-exit diagnostic-log-unavailable":"HUD product stage=child-exit",
        "child_exit_code",exitCode,childPid);
}
static bool startsWith(const WCHAR* value,const WCHAR* prefix) {
    while(*prefix)if(*value++!=*prefix++)return false;
    return true;
}
static DWORD wideLength(const WCHAR* text){DWORD count=0;while(text[count])++count;return count;}
static DWORD prepareResourcePaths() {
    const DWORD length=context.platform.GetModuleFileNameW(context.mainModule,lensPath,32768);
    if(!length)return errorOr(ERROR_MOD_NOT_FOUND);
    if(length>=32768)return ERROR_FILENAME_EXCED_RANGE;
    for(DWORD i=0;i<length;++i)if(lensPath[i]==L'/')lensPath[i]=L'\\';
    DWORD directory=length;
    while(directory&&lensPath[directory-1]!=L'\\'&&lensPath[directory-1]!=L'/')--directory;
    if(!directory)return ERROR_BAD_PATHNAME;
    const bool extended=startsWith(lensPath,L"\\\\?\\");
    const bool unc=!extended&&startsWith(lensPath,L"\\\\");
    const WCHAR* prefix=extended?L"":(unc?L"\\\\?\\UNC\\":L"\\\\?\\");
    const DWORD prefixLength=wideLength(prefix),skip=unc?2:0;
    const DWORD finalDirectory=directory+prefixLength-skip;
    static const WCHAR dllName[]=L"BF2OE\\bin\\BF2OE.LensMVP.dll";
    const WCHAR* aiName=BF2OEAIAsyncBridgeRequested()?L"BF2OE\\bin\\ai-async\\AIDLL.dll":L"BF2OE\\bin\\AIDLL.dll";
    static const WCHAR fallbackAiName[]=L"BF2OE\\bin\\AIDLL.dll";
    static const WCHAR logName[]=L"BF2OE\\logs\\BF2OE.NativeStartup.log";
    if(finalDirectory+wideLength(dllName)>=32768||finalDirectory+wideLength(logName)>=32768||
       finalDirectory+wideLength(aiName)>=32768||finalDirectory+wideLength(fallbackAiName)>=32768)return ERROR_FILENAME_EXCED_RANGE;
    // Add an extended path prefix in-place; do not move a live request/owner.
    if(prefixLength) {
        for(DWORD i=directory;i>skip;--i)lensPath[i-1+prefixLength-skip]=lensPath[i-1];
        for(DWORD i=0;i<prefixLength;++i)lensPath[i]=prefix[i];
    }
    for(DWORD i=0;i<finalDirectory;++i){startupLogPath[i]=lensPath[i];aiPath[i]=lensPath[i];aiFallbackPath[i]=lensPath[i];}
    for(DWORD i=0;i<=wideLength(aiName);++i)aiPath[finalDirectory+i]=aiName[i];
    for(DWORD i=0;i<=wideLength(fallbackAiName);++i)aiFallbackPath[finalDirectory+i]=fallbackAiName[i];
    for(DWORD i=0;i<=wideLength(logName);++i)startupLogPath[finalDirectory+i]=logName[i];
    for(DWORD i=0;i<=wideLength(dllName);++i)lensPath[finalDirectory+i]=dllName[i];
    return ERROR_SUCCESS;
}
static DWORD ensureLogDirectories() {
    // The ordinary caller creates both levels before either independent feature
    // runs. A file at either level is rejected; core COM success still survives.
    static WCHAR directory[32768];
    const DWORD length=wideLength(startupLogPath);
    if(!length)return ERROR_BAD_PATHNAME;
    DWORD end=length;while(end&&startupLogPath[end-1]!=L'\\')--end;
    if(!end)return ERROR_BAD_PATHNAME;
    for(DWORD i=0;i<end;++i)directory[i]=startupLogPath[i];directory[end-1]=0;
    DWORD parent=end-1;while(parent&&directory[parent-1]!=L'\\')--parent;
    if(!parent)return ERROR_BAD_PATHNAME;
    directory[parent-1]=0;
    if(!context.createDirectoryW(directory,nullptr)) {
        DWORD error=errorOr(ERROR_PATH_NOT_FOUND);
        if(error!=ERROR_ALREADY_EXISTS)return error;
        const DWORD attributes=context.getFileAttributesW(directory);
        if(attributes==INVALID_FILE_ATTRIBUTES)return errorOr(ERROR_PATH_NOT_FOUND);
        if(!(attributes&FILE_ATTRIBUTE_DIRECTORY))return ERROR_DIRECTORY;
    }
    directory[parent-1]=L'\\';
    if(!context.createDirectoryW(directory,nullptr)) {
        DWORD error=errorOr(ERROR_PATH_NOT_FOUND);
        if(error!=ERROR_ALREADY_EXISTS)return error;
        const DWORD attributes=context.getFileAttributesW(directory);
        if(attributes==INVALID_FILE_ATTRIBUTES)return errorOr(ERROR_PATH_NOT_FOUND);
        if(!(attributes&FILE_ATTRIBUTE_DIRECTORY))return ERROR_DIRECTORY;
    }
    return ERROR_SUCCESS;
}
static void loadLensLibrary(HMODULE kernel) {
    if(!BF2OELensComponentFlags()&&!BF2OESwimSceneEnabled()&&!BF2OEAdsSightRequested()&&!BF2OEDebugHotkeysEnabled())return;
    if(!lensPath[0])return;
    context.loadLibraryW=reinterpret_cast<LoadLibraryWFn>(context.procedure(kernel,"LoadLibraryW"));
    if(!context.loadLibraryW){diagnostic("Lens MVP LoadLibraryW resolution failed",errorOr(ERROR_PROC_NOT_FOUND));return;}
    context.lensModule=context.loadLibraryW(lensPath);
    if(!context.lensModule){diagnostic("Lens MVP sibling DLL load failed; missing-texture branch remains independent",errorOr(ERROR_MOD_NOT_FOUND));return;}
    context.lensInitialize=reinterpret_cast<LensInitializeFn>(context.procedure(context.lensModule,"BF2OELensMVPInitialize"));
    if(!context.lensInitialize){diagnostic("Lens MVP Initialize export missing; loaded DLL reference retained",errorOr(ERROR_PROC_NOT_FOUND));return;}
    diagnostic("Lens MVP DLL loaded; waiting for actual renderer load",ERROR_SUCCESS);
}
static volatile LONG textureStatusReported;
static DWORD WINAPI showTextureStatus(void* text) {
    context.platform.MessageBoxW(nullptr,static_cast<const WCHAR*>(text),L"BF2OE 缺图容错安装状态",
        MB_OK|MB_ICONWARNING|MB_SETFOREGROUND|MB_TOPMOST);return 0;
}
static void textureStatus(bool enabled,bool initialized) {
    const DWORD state=BF2OEMissingTextureInstallationState();
    const char* stage=!enabled?"missing-texture disabled":state==0?"missing-texture waiting for renderer":
        initialized&&state==3?"missing-texture installed":state==4?"missing-texture published but unconfirmed; restart required":
        state==1?"missing-texture installation in progress":"missing-texture unsupported/conflict or installation rejected";
    diagnostic(stage,ERROR_SUCCESS);
    // Waiting/disabled/installed are logged, not alarming prompts. Only the first
    // terminal failure gets the existing asynchronous UI style, after Initialize.
    if(!enabled||state<2||state==3||_InterlockedCompareExchange(&textureStatusReported,1,0)!=0)return;
    const WCHAR* message=state==4?
        L"缺图容错补丁已写入，但保护或缓存确认失败。请退出并重新启动游戏；不能视为容错已完整安装。":
        L"已开启缺图容错，但当前渲染器不支持、补丁冲突或安装失败，保护未实际启用。请查看 BF2OE/logs/BF2OE.MissingTexture.log。全屏报错提示与容错安装状态独立。";
    HANDLE thread=context.platform.CreateThread(nullptr,0,showTextureStatus,const_cast<WCHAR*>(message),0,nullptr);
    if(thread)context.platform.CloseHandle(thread);else diagnostic("missing-texture status notice unavailable",errorOr(ERROR_GEN_FAILURE));
}
#include "hud_product_startup.hpp"
static particle_gas::renderer_hooks::Hooks gasHooks{};
static void observeGasRenderer(HMODULE module) {
    if(!module||!BF2OEAIEnhancementEnabled())return;
    const bool active=gasHooks.attach(module,context.platform,rendererReadRange,
        {BF2OEGasMutationBegin,BF2OEGasMutationEnd});
    bf2oe_renderer_image::View image={};
    const bool ready=active&&bf2oe_renderer_image::safeInspect(module,image,rendererReadRange)==bf2oe_renderer_image::Accepted;
    BF2OEGasRendererState(ready?module:nullptr,ready?image.size:0);
    diagnostic(ready?"particle gas: shared empty classification per native player pass":
                     "particle gas: unsupported/conflicting renderer; original per-player scan retained",
                     ready?ERROR_SUCCESS:ERROR_REVISION_MISMATCH);
}
static void observeRenderer(HMODULE module) {
    if(!module||context.module("RendDX9.dll")!=module)return;
    observeGasRenderer(module);
    const bool textureEnabled=BF2OEMissingTextureFallbackEnabled()!=0;
    const bool textureInstalled=textureEnabled&&BF2OEMissingTextureInitialize(module,&context.platform,context.mainModule)!=FALSE;
    textureStatus(textureEnabled,textureInstalled);
    const bool crosshair=BF2OEDynamicCrosshairEnabled()!=0;
    BF2OEDynamicCrosshairRendererAttach(module,crosshair?1u:0u,rendererReadRange);
    const DWORD lensPermissions=BF2OELensComponentFlags();
    const bool lensRequested=lensPermissions&&context.lensInitialize;
    const bool swimRequested=BF2OESwimSceneEnabled()!=0;
    const bool r6=lensRequested&&bf2oe_lens_renderer::compatible(module,rendererReadRange);
    startHudProduct();
    if(lensRequested) {
        BF2OELensFovRendererAttach(module,r6?1u:0u);
        diagnostic(r6?"Lens supported physical identity and live relocated FOV windows verified":"Lens FOV mapping unsupported renderer; native FOV retained",r6?ERROR_SUCCESS:ERROR_REVISION_MISMATCH);
    }
    const DWORD debugHotkeys=BF2OEDebugHotkeysEnabled();
    if(context.lensInitialize&&(lensPermissions||swimRequested||debugHotkeys)) {
        const bf2oe_lens_mvp::Settings settings={
            sizeof(bf2oe_lens_mvp::Settings),1,float(BF2OELensMagnificationPermille())/1000.0f,1,
            &BF2OELensMVPAdsActive,&BF2OELensFovProbeRead,&BF2OELensEffectControl,
            float(BF2OELensMinimumMagnificationPermille())/1000.0f,BF2OELensPreserveDetailsEnabled(),
            BF2OELensRegionScalePercent(),lensPermissions,swimRequested?&BF2OESwimSceneRead:nullptr,debugHotkeys};
        const bool initialized=context.lensInitialize(module,context.mainModule,&settings)!=FALSE;
        if(!initialized&&_InterlockedCompareExchange(&lensFailureReported,1,0)==0)
            diagnostic("Lens MVP renderer initialization rejected",errorOr(ERROR_GEN_FAILURE));
        if(initialized&&swimRequested) {
            auto swimEntryInitialize=reinterpret_cast<SwimEntryInitializeFn>(context.procedure(
                context.lensModule,"BF2OELensMVPSwimEntryInitialize"));
            BF2OESwimEntryGeometryEnable(swimEntryInitialize?
                swimEntryInitialize(module,&BF2OESwimEntryGeometryRead):0u);
        }
    }
    // Geometry upload and camera identity also serve the independent lens.
    // This does not enable the reload feature or change its policy.
    const bool reloadSight=BF2OEAdsSightRequested()!=0;
    if(context.lensModule&&(reloadSight||(lensRequested&&(lensPermissions&bf2oe_lens_effect::Magnification)))) {
        const auto open=reinterpret_cast<AdsSightInitializeFn>(context.procedure(
            context.lensModule,"BF2OELensMVPAdsSightInitialize"));
        const auto lookup=open?open(module,context.mainModule,&BF2OEAdsSightRead):nullptr;
        if(reloadSight)BF2OEAdsSightBind(module,lookup);
        if(!lookup)diagnostic(open?"ADS sight initialization rejected":"ADS sight export missing",
                              open?ERROR_NOT_SUPPORTED:ERROR_PROC_NOT_FOUND);
    }
}
static bool publishObservers(DWORD* loadA,DWORD* loadExA,DWORD* procedure,DWORD* freeLibrary) {
    const bool receipts=BF2OEAIAsyncBridgeRequested()!=0;
    if(receipts&&!bf2oe_ai_receipts::native_receipts_ready())return false;
    struct Slot { DWORD* at; DWORD before,after; };
    Slot slots[4]={
        {loadA,reinterpret_cast<DWORD>(context.originalLoadA),reinterpret_cast<DWORD>(&MissingTextureObserveLoadA)},
        {loadExA,reinterpret_cast<DWORD>(context.originalLoadExA),reinterpret_cast<DWORD>(&MissingTextureObserveLoadExA)},
        {procedure,reinterpret_cast<DWORD>(context.procedure),reinterpret_cast<DWORD>(&MissingTextureObserveProcedure)},
        {freeLibrary,reinterpret_cast<DWORD>(context.ai.freeLibrary),reinterpret_cast<DWORD>(&MissingTextureObserveFreeLibrary)}};
    // Gas sharing also needs renderer lifetime invalidation when async is off.
    // Its FreeLibrary path calls the real API directly, without AI receipts.
    if(!receipts&&BF2OEAIEnhancementEnabled())slots[2]=slots[3];
    const unsigned count=receipts?4:BF2OEAIEnhancementEnabled()?3:2;
    for(unsigned i=0;i<count;++i)if(!slots[i].at||*slots[i].at!=slots[i].before)return false;
    // All four B420 IAT slots are in the same original page. Publication runs
    // on startup's only engine thread, BEFORE any native owner can enter.
    DWORD old=0;
    if(!context.platform.VirtualProtect(loadExA,0x104,PAGE_READWRITE,&old))return false;
    unsigned published=0;
    for(;published<count;++published) {
        const Slot& slot=slots[published];
        if(static_cast<DWORD>(_InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(slot.at),
            static_cast<LONG>(slot.after),static_cast<LONG>(slot.before)))!=slot.before)break;
    }
    const bool complete=published==count;
    bool clean=true;
    if(!complete)while(published) {
        const Slot& slot=slots[--published];
        if(static_cast<DWORD>(_InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(slot.at),
            static_cast<LONG>(slot.before),static_cast<LONG>(slot.after)))!=slot.after)clean=false;
    }
    DWORD ignored=0;
    const BOOL restored=context.platform.VirtualProtect(loadExA,0x104,old,&ignored);
    if(!clean||!restored)context.platform.OutputDebugStringA("BF2OE native startup: observer publication rollback/protection unconfirmed; startup must stop\n");
    // Never reset receipt storage/trampolines after uncertain publication.
    return complete&&clean&&restored;
}
static void observeAudioModules() {
    context.platform.AcquireSRWLockExclusive(&audioRouteLock);
    if(!context.audioState.selected){context.platform.ReleaseSRWLockExclusive(&audioRouteLock);return;}
    const DWORD e=bf2oe_audio_route::observe_modules(context.ai,context.audioState);
    const DWORD state=context.audioState.observation;
    if(e)context.audioState.error=e;
    context.platform.ReleaseSRWLockExclusive(&audioRouteLock);
    if(e){
        if(static_cast<DWORD>(_InterlockedExchange(&audioReportedError,static_cast<LONG>(e)))!=e)
            diagnostic("audio 1.3.0 module observation failed/conflicted; device state unobserved",e);
    }else if(static_cast<DWORD>(_InterlockedExchange(&audioReportedState,static_cast<LONG>(state)))!=state){
        if(state==bf2oe_audio_route::TRIO_MODULES_OBSERVED)
            diagnostic("audio 1.3.0 TRIO_MODULES_OBSERVED; private module paths verified; device state unobserved",0);
        else if(state==bf2oe_audio_route::FRONTEND_LOADED)
            diagnostic("audio 1.3.0 FRONTEND_LOADED; private frontend path verified; device state unobserved",0);
        else diagnostic("audio 1.3.0 selected frontend no longer observed; device state unobserved",0);
    }
}
#include "ai-product/native/ai_product_startup.hpp"
static bool initialize(HMODULE mainModule) {
    auto* base=reinterpret_cast<BYTE*>(mainModule);
    const auto* nt=checkedMain(base);
    if(!nt)return false;
    DWORD* module=kernelSlot(base,nt,"GetModuleHandleA");
    DWORD* procedure=kernelSlot(base,nt,"GetProcAddress");
    DWORD* loadA=kernelSlot(base,nt,"LoadLibraryA");
    DWORD* loadExA=kernelSlot(base,nt,"LoadLibraryExA");
    DWORD* freeLibrary=kernelSlot(base,nt,"FreeLibrary");
    if(module!=reinterpret_cast<DWORD*>(base+0x47F148) ||
       procedure!=reinterpret_cast<DWORD*>(base+0x47F14C) ||
       loadA!=reinterpret_cast<DWORD*>(base+0x47F1B8) ||
       loadExA!=reinterpret_cast<DWORD*>(base+0x47F0B8) ||
       freeLibrary!=reinterpret_cast<DWORD*>(base+0x47F17C) || !*module || !*procedure)return false;
    context.module=reinterpret_cast<GetModuleHandleAFn>(*module);
    context.procedure=reinterpret_cast<GetProcAddressFn>(*procedure);
    HMODULE kernel=context.module("kernel32.dll"),user=context.module("user32.dll");
    if(!kernel||!user)return false;
    rendererVirtualQuery=reinterpret_cast<RendererVirtualQueryFn>(context.procedure(kernel,"VirtualQuery"));
    context.mainModule=mainModule;
    context.originalLoadA=reinterpret_cast<LoadLibraryAFn>(context.procedure(kernel,"LoadLibraryA"));
    context.originalLoadExA=reinterpret_cast<LoadLibraryExAFn>(context.procedure(kernel,"LoadLibraryExA"));
    if(!context.originalLoadA||!context.originalLoadExA||!resolvePlatform(kernel,user))return false;
    const DWORD pathError=prepareResourcePaths();
    if(pathError){lensPath[0]=0;startupLogPath[0]=0;aiPath[0]=0;aiFallbackPath[0]=0;diagnostic("BF2OE main-relative resource paths rejected",pathError);}
    else {
        const DWORD directoryError=ensureLogDirectories();
        if(directoryError)diagnostic("BF2OE logs directory rejected; successful missing-texture fallback remains independent",directoryError);
    }
    // Optional DLL failure never prevents the independent missing-texture hook.
    // Its normal reference and typed entry are stable before publishing observers.
    loadLensLibrary(kernel);
    if(!resolveAI(kernel))diagnostic("AI route API resolution failed; exact AI request will reject",errorOr(ERROR_PROC_NOT_FOUND));
    if(BF2OEAIAsyncBridgeRequested()&&!prepareAiProduct(kernel)) {
        diagnostic("AI automatic controller/hook preparation failed; original WinMain will not run",errorOr(ERROR_INVALID_FUNCTION));return false;
    }
    if(BF2OEAudioEnhancementEnabled()) {
        auto version=reinterpret_cast<bf2oe_audio_route::VersionFn>(context.procedure(context.module("ntdll.dll"),"RtlGetVersion"));
        const DWORD e=bf2oe_audio_route::prepare(context.ai,context.audioState,mainModule,version,context.platform.SetFilePointerEx);
        if(e){diagnostic("audio 1.3.0 private trio preflight rejected",e);return false;}
        diagnostic(context.audioState.officialMask==7?
            "audio 1.3.0 official trio identified; basic compatibility checks passed":
            "audio custom trio; compatibility unconfirmed; basic compatibility checks passed",0);
    }
    if(!publishObservers(loadA,loadExA,procedure,freeLibrary)) {
        context.platform.OutputDebugStringA("BF2OE missing texture startup: LoadLibrary IAT publication rejected\n");
        if(BF2OEAudioEnhancementEnabled())bf2oe_audio_route::fail(context.ai,context.audioState,errorOr(ERROR_INVALID_FUNCTION));
        return false;
    }
    textureStatus(BF2OEMissingTextureFallbackEnabled()!=0,false);
    const bool frameWait=bf2oe_frame_wait::install(base,bf2oe_frame_wait::resolve(kernel,context.procedure));
    diagnostic(frameWait?"frame-limit wait: high-resolution sleep with original native tail":
                         "frame-limit wait: original native loop retained",0);
    observeRenderer(context.module("RendDX9.dll"));
    return true;
}
static bool startAiControllerBeforeBridgeLoad(void*) {
    return bf2oe_ai_product::start_controller();
}
static void attachSwimAudio(HMODULE module){
    if(!module||!BF2OESwimSceneEnabled())return;
    const bool available=bf2oe_swim_audio_filter::attach(module,rendererReadRange,context.platform,context.procedure);
    diagnostic(available?"swim audio: software low-pass hooks installed":
        "swim audio: software low-pass hooks unavailable; native mix retained",0);
}
static HMODULE dispatchLoad(LPCSTR path,HANDLE file,DWORD flags,bool ex,const void* caller,
                           const bf2oe_ai_route::Identity& identity) {
    if(!context.originalLoadA||!context.originalLoadExA)return nullptr;
    const bool ordinary=!ex||bf2oe_ai_route::ordinary_flags(flags);
    const bool aiRequest=ordinary&&bf2oe_ai_route::native_request(path,caller,context.mainModule);
    const bool enhancedAiRequest=aiRequest&&BF2OEAIEnhancementEnabled();
    const bool audioRequest=bf2oe_audio_route::native_request(path,caller,context.mainModule);
    HMODULE result;DWORD error;
    if(BF2OEAudioEnhancementEnabled()&&audioRequest) {
        if(ex&&(file||flags)){
            context.platform.AcquireSRWLockExclusive(&audioRouteLock);
            if(!context.audioState.selected)bf2oe_audio_route::fail(context.ai,context.audioState,ERROR_INVALID_PARAMETER);
            context.platform.ReleaseSRWLockExclusive(&audioRouteLock);
            context.setLastError(ERROR_INVALID_PARAMETER);return nullptr;
        }
        const DWORD callerError=context.platform.GetLastError();
        context.platform.AcquireSRWLockExclusive(&audioRouteLock);
        context.setLastError(callerError);
        result=bf2oe_audio_route::select_and_load(context.ai,context.audioState);
        error=context.platform.GetLastError();
        context.platform.ReleaseSRWLockExclusive(&audioRouteLock);
        if(!result)diagnostic("audio 1.3.0 private frontend rejected; no root fallback",error);
        else {attachSwimAudio(result);observeAudioModules();}
        context.setLastError(error);return result;
    }
    if(enhancedAiRequest) {
        const DWORD callerError=context.platform.GetLastError();
        context.platform.AcquireSRWLockExclusive(&aiRouteLock);
        context.setLastError(callerError);
        const bf2oe_ai_config::Config aiConfig={BF2OEAIEnhancementBudgetPermille(),BF2OEAIEnhancementFollowEnabled()!=0};
        const bool asyncRequested=BF2OEAIAsyncBridgeRequested()!=0;
        const auto routeChoice=bf2oe_ai_route::select_product_route(
            asyncRequested,aiAsyncFallbackAttempted,aiAsyncFallbackActive);
        if(routeChoice==bf2oe_ai_route::ProductRouteChoice::Reject) {
            result=nullptr;error=aiAsyncFallbackError?aiAsyncFallbackError:ERROR_DLL_INIT_FAILED;
            if(!aiAsyncFallbackFailureReported) {
                diagnostic("AI async disabled; the one verified V022 fallback was rejected; later requests fail closed",error);
                aiAsyncFallbackFailureReported=true;
            }
        } else {
            const bool useAsyncBridge=bf2oe_ai_route::uses_async_bridge(routeChoice);
            const bf2oe_ai_route::Identity& routeIdentity=useAsyncBridge?identity:bf2oe_ai_route::v022Identity;
            const WCHAR* routePath=asyncRequested&&routeChoice==bf2oe_ai_route::ProductRouteChoice::TrustedV022?aiFallbackPath:aiPath;
            const auto selected=bf2oe_ai_route::select_and_load(context.ai,context.aiState,routeIdentity,routePath,ex,file,flags,aiConfig,
                useAsyncBridge?startAiControllerBeforeBridgeLoad:nullptr,nullptr);
            if(useAsyncBridge&&!selected.beforeModuleLoad)aiAsyncModuleLoadEntered=true;
            result=selected.module;error=selected.error;
            bool firstAiLoad=selected.firstLoad;
            if(selected.reason!=bf2oe_ai_route::RejectReason::None||selected.firstLoad)
                diagnostic(bf2oe_ai_route::reject_reason_name(selected.reason),error);
            if(selected.cleanupError)diagnostic("AI route handle cleanup failed",selected.cleanupError);

            if(useAsyncBridge&&selected.reason!=bf2oe_ai_route::RejectReason::None&&selected.beforeModuleLoad) {
                bf2oe_ai_session::Snapshot session{};
                const bool snapshotOkay=BF2OEAiSessionSnapshot(bf2oe_ai_session::AbiVersion,
                    sizeof(session),&session)==bf2oe_ai_session::Ok;
                if(snapshotOkay&&bf2oe_ai_route::claim_v022_fallback(true,selected,
                       aiAsyncModuleLoadEntered,context.aiState.acceptedModule!=nullptr,session,
                       aiAsyncFallbackAttempted)) {
                    // This branch runs only before an async LoadLibrary call and
                    // with an unbound session free of module/lease/execution debt.
                    diagnostic("AI async disabled after pre-load rejection; trying the trusted V022 enhanced route once",selected.error);
                    const auto fallback=bf2oe_ai_route::select_and_load(context.ai,context.aiState,
                        bf2oe_ai_route::v022Identity,aiFallbackPath,ex,file,flags,aiConfig);
                    if(fallback.reason!=bf2oe_ai_route::RejectReason::None||fallback.firstLoad)
                        diagnostic(fallback.reason==bf2oe_ai_route::RejectReason::None?
                            "AI trusted V022 fallback identity verified":bf2oe_ai_route::reject_reason_name(fallback.reason),
                            fallback.error);
                    if(fallback.cleanupError)diagnostic("AI V022 fallback cleanup failed",fallback.cleanupError);
                    result=fallback.module;error=fallback.error;firstAiLoad=fallback.firstLoad;
                    if(result) {
                        aiAsyncFallbackActive=true;
                        diagnostic("AI async is NOT enabled; trusted V022 enhanced route is active after the recorded async preflight failure",selected.error);
                    } else {
                        aiAsyncFallbackError=error?error:selected.error;
                        diagnostic("AI async disabled; trusted V022 fallback was also rejected; no unknown DLL was loaded",aiAsyncFallbackError);
                    }
                } else {
                    diagnostic("AI async pre-load rejection; V022 fallback withheld because module/session ownership is not proven empty",
                        selected.error?selected.error:ERROR_INVALID_STATE);
                }
            }
            if(result&&firstAiLoad) {
                const DWORD requested=BF2OEAITrajectoryRequested();
                const DWORD status=bf2oe_ai_trajectory::configure(result,context.ai.procedure,requested);
                if(status)diagnostic("Bot trajectory optimization unavailable; keeping native calculations",status);
                else if(requested)diagnostic("Bot trajectory optimization enabled",0);
            }
        }
        context.platform.ReleaseSRWLockExclusive(&aiRouteLock);
    } else {
        result=ex?context.originalLoadExA(path,file,flags):context.originalLoadA(path);
        error=context.platform.GetLastError();
    }
    if(enhancedAiRequest&&result) {
        // The original engine still owns this reference and calls initDll
        // after return. Apply the name fix to the selected enhanced AI module.
        using namespace bf2oe_ai_flashbang;
        context.platform.AcquireSRWLockExclusive(&aiRouteLock);
        const auto flashbang=apply(result,context.ai.configOperations,context.procedure);
        context.platform.ReleaseSRWLockExclusive(&aiRouteLock);
        if(flashbang.state==PatchState::Applied)diagnostic("AI flashbang substring recognition installed",0);
        if(flashbang.state==PatchState::Unsupported)diagnostic("AI flashbang recognition kept native: unsupported module window or CRT imports",flashbang.error);
        if(flashbang.state==PatchState::Failed)diagnostic("AI flashbang recognition write failed; original bytes restored when writable",flashbang.error);
        if(flashbang.cleanupError)diagnostic("AI flashbang recognition cleanup failed",flashbang.cleanupError);
    }
    if(ordinary&&audioRequest)attachSwimAudio(result);
    if(ordinary)observeRenderer(result);
    // A later ordinary main-EXE load is also a natural, non-loading observation
    // point. Module presence does not prove factory success or device activation.
    if(BF2OEAudioEnhancementEnabled()&&ordinary)observeAudioModules();
    context.setLastError(error);return result;
}
}

extern "C" void __cdecl BF2OEVaultDiagnostic(const char* stage) {
    using namespace bf2oe_missing_texture_startup;
    if(!context.platform.OutputDebugStringA||!stage)return;
    const DWORD prior=context.platform.GetLastError();
    diagnosticRecord(stage,nullptr,0,0);
    if(context.setLastError)context.setLastError(prior);
}

extern "C" void __cdecl BF2OEDynamicCrosshairDiagnostic(DWORD stage,DWORD reason) {
    using namespace bf2oe_missing_texture_startup;
    if(!context.platform.OutputDebugStringA)return;
    const char* label="dynamic-crosshair world unavailable";
    if(stage==1)label=reason?"dynamic-crosshair renderer rejected":"dynamic-crosshair renderer accepted";
    else if(reason==0)label="dynamic-crosshair world recovered";
    else if(reason==1)label="dynamic-crosshair waiting for actor/weapon/HUD; normal menu or no active infantry weapon";
    else if(reason==2)label="dynamic-crosshair waiting for renderer";
    else if(reason==3)label="dynamic-crosshair unsupported renderer vtable";
    else if(reason==4)label="dynamic-crosshair waiting for active camera";
    else if(reason==5)label="dynamic-crosshair unsupported camera vtable";
    else if(reason==6)label="dynamic-crosshair unsupported HUD view vtable";
    else if(reason==7)label="dynamic-crosshair unsupported deviation or projection data";
    else if(reason==20)label="dynamic-crosshair unsupported firearm interface";
    else if(reason==21)label="dynamic-crosshair unsupported weapon template interface";
    else if(reason==22)label="dynamic-crosshair unsupported deviation interface";
    diagnosticRecord(label,"reason",reason,0);
}
extern "C" BOOL __cdecl BF2OEMissingTextureStartup(HMODULE mainModule) {
    using namespace bf2oe_missing_texture_startup;
    if(!mainModule||!BF2OENativeStartupRequested())return FALSE;
    const LONG prior=_InterlockedCompareExchange(&startupPhase,1,0);
    if(prior)return prior==2&&context.mainModule==mainModule;
    const bool okay=initialize(mainModule);
    _InterlockedExchange(&startupPhase,okay?2:3);
    return okay?TRUE:FALSE;
}
extern "C" HMODULE WINAPI MissingTextureObserveLoadA(LPCSTR path) {
    using namespace bf2oe_missing_texture_startup;
    return dispatchLoad(path,nullptr,0,false,_ReturnAddress(),bf2oe_ai_route::selected_identity(BF2OEAIAsyncBridgeRequested()!=0));
}
extern "C" HMODULE WINAPI MissingTextureObserveLoadExA(LPCSTR path,HANDLE file,DWORD flags) {
    using namespace bf2oe_missing_texture_startup;
    return dispatchLoad(path,file,flags,true,_ReturnAddress(),bf2oe_ai_route::selected_identity(BF2OEAIAsyncBridgeRequested()!=0));
}
extern "C" FARPROC WINAPI MissingTextureObserveProcedure(HMODULE module,LPCSTR name) {
    using namespace bf2oe_missing_texture_startup;
    FARPROC original=context.procedure(module,name);
    const DWORD error=context.platform.GetLastError();
    FARPROC observed=bf2oe_ai_receipts::observe_procedure(module,name,original,_ReturnAddress());
    context.setLastError(error);
    return observed;
}
extern "C" BOOL WINAPI MissingTextureObserveFreeLibrary(HMODULE module) {
    using namespace bf2oe_missing_texture_startup;
    const bool droppingRenderer=module&&module==gasHooks.module;
    if(droppingRenderer) {
        BF2OEGasRendererState(nullptr,0);
        gasHooks.detach(module);
    }
    const BOOL result=BF2OEAIAsyncBridgeRequested()?
        bf2oe_ai_receipts::observe_free_library(module,_ReturnAddress()):context.ai.freeLibrary(module);
    const DWORD error=context.platform.GetLastError();
    // A normal FreeLibrary may only decrement a reference or fail. Re-admit
    // our complete hooks if the same renderer is still loaded; no wait/join.
    if(droppingRenderer)observeGasRenderer(context.module("RendDX9.dll"));
    context.setLastError(error);return result;
}
extern "C" int __stdcall MissingTextureWinMain(HINSTANCE mainModule,HINSTANCE previousModule,LPSTR commandLine,int show) {
    FarBotCollisionOwnerThread=__readfsdword(0x24);
    const BOOL startup=BF2OEMissingTextureStartup(mainModule);
    if((BF2OEAudioEnhancementEnabled()||BF2OEAIAsyncBridgeRequested())&&!startup){
        FarBotCollisionOwnerThread=0;return ERROR_DLL_INIT_FAILED;
    }
    using WinMainFn=int (__stdcall*)(HINSTANCE,HINSTANCE,LPSTR,int);
    auto original=reinterpret_cast<WinMainFn>(reinterpret_cast<BYTE*>(mainModule)+0x2C50);
    const int result=original(mainModule,previousModule,commandLine,show);
    FarBotCollisionOwnerThread=0;
    bf2oe_frame_wait::finish();
    return result;
}
