#include "missing_texture_runtime.hpp"
#include <d3d9.h>
#include <intrin.h>
#include "missing_texture_text.hpp"
#include "native_guards.h"
#include "detour/texture_miss_thunk.h"
#include "com-upload/debug_texture_upload.h"
#include "com-upload/debug_checker_data.h"

using bf2oe_missing_texture::PlatformOps;
using bf2oe_missing_texture::Stats;
static PlatformOps platform;
static LONG platformReady;
static HMODULE selfModule;
static BYTE* renderer;
static BYTE* thunk;
enum InstallationState { NotAttempted,Installing,RejectedUnpatched,Active,ActiveUnconfirmed };
static LONG installationState,deferredReported,requestReportCount,failureReportCount;
static Stats stats={1,sizeof(Stats)};
static void Count(DWORD& value){_InterlockedIncrement(reinterpret_cast<volatile long*>(&value));}
static void Store(DWORD& value,DWORD replacement){_InterlockedExchange(reinterpret_cast<volatile long*>(&value),static_cast<long>(replacement));}
static DWORD Load(DWORD& value){return static_cast<DWORD>(_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&value),0,0));}
static Stats SnapshotStats(){Stats result={1,sizeof(Stats)};result.installed=Load(stats.installed);result.misses=Load(stats.misses);result.selected=Load(stats.selected);result.prepared=Load(stats.prepared);result.committed=Load(stats.committed);result.rejectedContext=Load(stats.rejectedContext);result.prepareFailures=Load(stats.prepareFailures);result.lastHRESULT=Load(stats.lastHRESULT);return result;}
static SRWLOCK diagnosticLock=SRWLOCK_INIT;
static void Log(const char* message){
    // Diagnostics retain their existing bounded-prefix role. The separate repair
    // list records full request bytes. No FILE/CRT dependency enters this payload.
    platform.OutputDebugStringA(message);
    platform.AcquireSRWLockExclusive(&diagnosticLock);
    static wchar_t path[32768],modulePath[32768];
    if(!path[0]) {
        const DWORD length=platform.GetModuleFileNameW(selfModule,modulePath,32768);
        if(!length||length>=32768){platform.ReleaseSRWLockExclusive(&diagnosticLock);return;}
        for(DWORD i=0;i<length;++i)if(modulePath[i]==L'/')modulePath[i]=L'\\';
        wchar_t* slash=LastSlash(modulePath);if(!slash){platform.ReleaseSRWLockExclusive(&diagnosticLock);return;}*(slash+1)=0;
        const bool extended=WideStarts(modulePath,L"\\\\?\\"),unc=!extended&&WideStarts(modulePath,L"\\\\");
        if(!extended)WideCopy(path,unc?L"\\\\?\\UNC\\":L"\\\\?\\");
        if(WideCat(path,modulePath+(unc?2:0))||WideCat(path,L"BF2OE\\logs\\BF2OE.MissingTexture.log")) {
            path[0]=0;platform.ReleaseSRWLockExclusive(&diagnosticLock);return;
        }
    }
    char prefix[48];TextBuilder<char> line(prefix,sizeof(prefix));line.Append("PID=");line.Decimal(platform.GetCurrentProcessId());line.Append(" ");
    HANDLE file=platform.CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file!=INVALID_HANDLE_VALUE){DWORD ignored=0;platform.WriteFile(file,prefix,static_cast<DWORD>(line.used),&ignored,nullptr);platform.WriteFile(file,message,static_cast<DWORD>(ByteLength(message)),&ignored,nullptr);platform.WriteFile(file,"\r\n",2,&ignored,nullptr);platform.CloseHandle(file);}
    platform.ReleaseSRWLockExclusive(&diagnosticLock);
}
#include "missing_texture_notice.hpp"

namespace bf2oe {
namespace {
const GUID kBaseTexture9={0x580ca87e,0x1d3c,0x4d54,{0x99,0x1d,0xb7,0xd3,0xe3,0xc2,0x98,0xce}};
template<class T> struct OwnedCom{T* value;OwnedCom():value(nullptr){}~OwnedCom(){if(value)value->Release();}private:OwnedCom(const OwnedCom&);OwnedCom& operator=(const OwnedCom&);};
HRESULT Validate(IDirect3DTexture9* texture,D3DPOOL pool){if(!texture||texture->GetLevelCount()!=7)return E_FAIL;for(UINT mip=0;mip<7;++mip){D3DSURFACE_DESC desc;HRESULT hr=texture->GetLevelDesc(mip,&desc);if(FAILED(hr))return hr;if(desc.Width!=(64u>>mip)||desc.Height!=(64u>>mip)||desc.Format!=D3DFMT_A8R8G8B8||desc.Pool!=pool||desc.Usage!=0)return E_FAIL;}return S_OK;}
HRESULT Upload(IDirect3DTexture9* texture){for(UINT mip=0;mip<7;++mip){const UINT width=64u>>mip,rowBytes=width*sizeof(DWORD);D3DLOCKED_RECT rect;HRESULT hr=texture->LockRect(mip,&rect,0,0);if(FAILED(hr))return hr;if(!rect.pBits||rect.Pitch<static_cast<INT>(rowBytes)){hr=texture->UnlockRect(mip);return FAILED(hr)?hr:D3DERR_INVALIDCALL;}const DWORD* source=kDebugCheckerPixels+kDebugCheckerMipOffsets[mip];for(UINT row=0;row<width;++row)BytesCopy(static_cast<BYTE*>(rect.pBits)+row*rect.Pitch,source+row*width,rowBytes);hr=texture->UnlockRect(mip);if(FAILED(hr))return hr;}return S_OK;}
}
#ifndef BF2OE_MISSING_TEXTURE_FIXTURE_COM
HRESULT PrepareDebugTexture(IDirect3DDevice9* device,D3DPOOL pool,PreparedTexture* out){
    if(!out)return E_POINTER;BytesZero(out,sizeof(*out));if(!device)return E_POINTER;if(pool!=D3DPOOL_MANAGED&&pool!=D3DPOOL_DEFAULT)return E_INVALIDARG;
    OwnedCom<IDirect3DTexture9> target,staging;HRESULT hr=device->CreateTexture(64,64,7,0,D3DFMT_A8R8G8B8,pool,&target.value,nullptr);if(FAILED(hr))return hr;hr=Validate(target.value,pool);if(FAILED(hr))return hr;IDirect3DTexture9* upload=target.value;
    if(pool==D3DPOOL_DEFAULT){hr=device->CreateTexture(64,64,7,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&staging.value,nullptr);if(FAILED(hr))return hr;hr=Validate(staging.value,D3DPOOL_SYSTEMMEM);if(FAILED(hr))return hr;upload=staging.value;}
    hr=Upload(upload);if(FAILED(hr))return hr;if(pool==D3DPOOL_DEFAULT){hr=device->UpdateTexture(staging.value,target.value);if(FAILED(hr))return hr;}
    OwnedCom<IDirect3DBaseTexture9> base;hr=target.value->QueryInterface(kBaseTexture9,reinterpret_cast<void**>(&base.value));if(FAILED(hr))return hr;if(!base.value||base.value->GetType()!=D3DRTYPE_TEXTURE)return E_FAIL;
    const ImageInfo info={64,64,1,7,D3DFMT_A8R8G8B8,D3DRTYPE_TEXTURE,4};out->base=base.value;out->info=info;base.value=nullptr;return S_OK;
}
void ReleasePreparedTexture(PreparedTexture* texture){if(!texture)return;if(texture->base)texture->base->Release();BytesZero(texture,sizeof(*texture));}
#endif
}
static bool TakeReportBudget(LONG& used,LONG limit){LONG previous=_InterlockedCompareExchange(&used,0,0);while(previous<limit){const LONG observed=_InterlockedCompareExchange(&used,previous+1,previous);if(observed==previous)return true;previous=observed;}return false;}
enum RequestStage {Candidate=1,Committed=2};
static void ReportRequest(const char* name,DWORD stage){if(!TakeReportBudget(requestReportCount,16))return;if(!name)name="<unavailable>";char copy[256];unsigned count=0;while(count<sizeof(copy)-1&&name[count]){copy[count]=name[count];++count;}const bool truncated=name[count]!=0;copy[count]=0;char buffer[416];TextBuilder<char> text(buffer,sizeof(buffer));text.Append("G1 uniform2D fallback ");text.Append(stage==Candidate?"candidate":"committed");text.Append(" for flag-nonzero parsing miss; source type unknown: ");text.Append(copy);if(truncated)text.Append(" [truncated]");Log(buffer);}
static void Failure(const char* stage,HRESULT hr){Store(stats.lastHRESULT,static_cast<DWORD>(hr));if(!TakeReportBudget(failureReportCount,8))return;char buffer[224];TextBuilder<char> text(buffer,sizeof(buffer));text.Append("G1 uniform2D fallback rejected before commit: ");text.Append(stage);text.Append(", HRESULT=0x");text.Hex(static_cast<DWORD>(hr));Log(buffer);}
template<class T> static T& Field(void* object,ptrdiff_t offset){return *reinterpret_cast<T*>(static_cast<BYTE*>(object)+offset);}
static const char* RequestName(void* originalFrame){void* object=Field<void*>(originalFrame,8);using CStr=const char*(__thiscall*)(const void*);auto cstr=*reinterpret_cast<CStr*>(renderer+0x1DB0D8);return object&&cstr?cstr(object):nullptr;}
extern "C" int __cdecl TryMissingTexture(void* originalFrame){
    Count(stats.misses);void* manager=Field<void*>(originalFrame,-4);void* wrapper=Field<void*>(originalFrame,12);
    if(!manager||manager!=*reinterpret_cast<void**>(renderer+0x23B974)||!wrapper||Field<void*>(wrapper,0)!=renderer+0x1DC468||Field<void*>(wrapper,8)!=nullptr||Field<BYTE>(wrapper,0x50)!=0||Field<DWORD>(wrapper,4)<2){Count(stats.rejectedContext);Failure("native manager/wrapper context",E_INVALIDARG);return 0;}
    auto* device=Field<IDirect3DDevice9*>(manager,12);const DWORD pool=Field<DWORD>(manager,0x20);if(!device||Field<DWORD>(wrapper,0x4C)!=pool){Count(stats.rejectedContext);Failure("device or pool mismatch",E_INVALIDARG);return 0;}
    Count(stats.selected);const char* name=RequestName(originalFrame);ReportRequest(name,Candidate);bf2oe::PreparedTexture prepared;BytesZero(&prepared,sizeof(prepared));const HRESULT hr=bf2oe::PrepareDebugTexture(device,static_cast<D3DPOOL>(pool),&prepared);Store(stats.lastHRESULT,static_cast<DWORD>(hr));if(FAILED(hr)){Count(stats.prepareFailures);Failure("COM prepare",hr);return 0;}Count(stats.prepared);
    bf2oe::ImageInfo createDesc=prepared.info;createDesc.imageFileFormat=0x7FFFFFFF;using Install=unsigned char(__thiscall*)(void*,IDirect3DBaseTexture9*,const bf2oe::ImageInfo*);using SetInfo=void(__thiscall*)(void*,const bf2oe::ImageInfo*);
    reinterpret_cast<Install>(renderer+0x14A10)(wrapper,prepared.base,&createDesc);reinterpret_cast<SetInfo>(renderer+0x149F0)(wrapper,&prepared.info);bf2oe::ReleasePreparedTexture(&prepared);Count(stats.committed);ReportRequest(name,Committed);bf2oe_notice::AfterSuccessfulCommit(name);return 1;
}
static bool CheckRenderer(BYTE* base){if(!base)return false;const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>0x1000)return false;const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC)return false;if(nt->FileHeader.TimeDateStamp!=textureTimestamp||nt->OptionalHeader.SizeOfImage<textureRequiredEnd)return false;const DWORD delta=static_cast<DWORD>(reinterpret_cast<uintptr_t>(base))-texturePreferredBase;for(const auto& guard:textureGuards){if(guard.rva>nt->OptionalHeader.SizeOfImage||guard.size>nt->OptionalHeader.SizeOfImage-guard.rva)return false;for(DWORD i=0;i<guard.size;++i){BYTE wanted=guard.data[i];for(DWORD k=0;k<guard.relocCount;++k){DWORD start=guard.reloc[k];if(i>=start&&i<start+4){DWORD value;BytesCopy(&value,guard.data+start,4);value+=delta;wanted=static_cast<BYTE>(value>>(8*(i-start)));break;}}if(base[guard.rva+i]!=wanted)return false;}}return true;}
static HRESULT Win32Failure(){const DWORD error=platform.GetLastError();return HRESULT_FROM_WIN32(error?error:ERROR_GEN_FAILURE);}
static void InstallationError(const char* stage,HRESULT hr,bool patched){Store(stats.lastHRESULT,static_cast<DWORD>(hr));char buffer[256];TextBuilder<char> text(buffer,sizeof(buffer));text.Append("EXE missing-texture installation incomplete: ");text.Append(stage);text.Append(", HRESULT=0x");text.Hex(static_cast<DWORD>(hr));text.Append(", patchWritten=");text.Decimal(patched?1:0);text.Append(patched?"; EXE/thunk retained; restart required":"; no own jump published");Log(buffer);}
static BOOL RejectUnpatched(const char* stage,HRESULT hr,BYTE* code=nullptr){if(code)platform.VirtualFree(code,0,MEM_RELEASE);InstallationError(stage,hr,false);_InterlockedExchange(&installationState,RejectedUnpatched);return FALSE;}
static bool BindPlatform(const PlatformOps* operations,HMODULE mainModule){
    if(_InterlockedCompareExchange(&platformReady,0,0)==2)return true;
    if(!operations||operations->size!=sizeof(PlatformOps)||!mainModule)return false;
    const BYTE* raw=reinterpret_cast<const BYTE*>(operations);for(size_t offset=4;offset<sizeof(PlatformOps);offset+=4){DWORD address;BytesCopy(&address,raw+offset,4);if(!address)return false;}
    if(_InterlockedCompareExchange(&platformReady,1,0)!=0)return false;
    BytesCopy(&platform,operations,sizeof(platform));selfModule=mainModule;_InterlockedExchange(&platformReady,2);return true;
}
extern "C" BOOL __cdecl BF2OEMissingTextureInitialize(HMODULE module,const PlatformOps* operations,HMODULE mainModule){
    if(!BindPlatform(operations,mainModule))return FALSE;
    const LONG state=_InterlockedCompareExchange(&installationState,NotAttempted,NotAttempted);if(state!=NotAttempted)return state==Active;
    if(!module){Store(stats.lastHRESULT,static_cast<DWORD>(HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)));if(_InterlockedCompareExchange(&deferredReported,1,0)==0)Log("EXE renderer not loaded: installation deferred without consuming the attempt");return FALSE;}
    if(_InterlockedCompareExchange(&installationState,Installing,NotAttempted)!=NotAttempted)return FALSE;
    BYTE* base=reinterpret_cast<BYTE*>(module);if(!CheckRenderer(base))return RejectUnpatched("renderer identity/local byte guards",HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    BYTE original[5]={0x68};const DWORD originalOperand=static_cast<DWORD>(reinterpret_cast<uintptr_t>(base+0x1DC333));BytesCopy(original+1,&originalOperand,4);if(!BytesEqual(base+0x18908,original,5))return RejectUnpatched("patch conflict after guard validation",HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS));
    BYTE* code=static_cast<BYTE*>(platform.VirtualAlloc(nullptr,bf2oe_texture_miss::kThunkSize,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));if(!code)return RejectUnpatched("allocate unpublished thunk",Win32Failure());
    bf2oe_texture_miss::Targets targets={static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&TryMissingTexture)),static_cast<uint32_t>(reinterpret_cast<uintptr_t>(base+0x18CF2)),static_cast<uint32_t>(reinterpret_cast<uintptr_t>(base+0x1890D))};
    if(!bf2oe_texture_miss::Build(code,bf2oe_texture_miss::kThunkSize,static_cast<uint32_t>(reinterpret_cast<uintptr_t>(code)),targets,original))return RejectUnpatched("build unpublished thunk",E_INVALIDARG,code);
    DWORD old=0;if(!platform.VirtualProtect(code,bf2oe_texture_miss::kThunkSize,PAGE_EXECUTE_READ,&old))return RejectUnpatched("protect unpublished thunk",Win32Failure(),code);
    if(!platform.FlushInstructionCache(platform.GetCurrentProcess(),code,bf2oe_texture_miss::kThunkSize))return RejectUnpatched("flush unpublished thunk",Win32Failure(),code);
    if(!BytesEqual(base+0x18908,original,5))return RejectUnpatched("patch conflict before page change",HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS),code);
    if(!platform.VirtualProtect(base+0x18908,5,PAGE_EXECUTE_READWRITE,&old))return RejectUnpatched("make target patch writable",Win32Failure(),code);
    // Main EXE and its native payload are process-resident. No DLL PIN is needed.
    if(!BytesEqual(base+0x18908,original,5)){DWORD ignored=0;if(!platform.VirtualProtect(base+0x18908,5,old,&ignored))InstallationError("restore target protection without own patch",Win32Failure(),false);return RejectUnpatched("patch conflict immediately before write",HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS),code);}
    BYTE patch[5]={0xE9};const DWORD relative=static_cast<DWORD>(reinterpret_cast<uintptr_t>(code)-(reinterpret_cast<uintptr_t>(base+0x18908)+5));BytesCopy(patch+1,&relative,4);
    renderer=base;thunk=code;BytesCopy(base+0x18908,patch,5);Store(stats.installed,1);
    bool complete=true;DWORD ignored=0;if(!platform.VirtualProtect(base+0x18908,5,old,&ignored)){InstallationError("restore target protection after patch",Win32Failure(),true);complete=false;}if(!platform.FlushInstructionCache(platform.GetCurrentProcess(),base+0x18908,5)){InstallationError("flush target after patch",Win32Failure(),true);complete=false;}
    _InterlockedExchange(&installationState,complete?Active:ActiveUnconfirmed);if(!complete)return FALSE;Store(stats.lastHRESULT,S_OK);Log("installed EXE uniform ordinary2D fallback for admitted flag-nonzero parsing misses; source texture type unknown");return TRUE;
}
extern "C" DWORD __cdecl BF2OEMissingTextureInstallationState(){return static_cast<DWORD>(_InterlockedCompareExchange(&installationState,0,0));}
extern "C" BOOL __cdecl BF2OEMissingTextureGetStats(Stats* output,DWORD size){if(!output||size!=sizeof(Stats))return FALSE;*output=SnapshotStats();return TRUE;}
