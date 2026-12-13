#pragma once
#include <tlhelp32.h>
#include <intrin.h>
#include "ai_config.hpp"
#include "ai_inventory_cache.hpp"
#include "ai_bridge_identity_contract.hpp"
#include "ai_bridge_identity.generated.hpp"
#include "ai-product/native/ai_product_runtime.hpp"

// Main-image resident helpers. No CRT, imports, load/init of a second AI service,
// or second engine initialization. ABI-v2 binds a verified module lifecycle;
// no async reference is acquired here and no readiness is implied.
// Caller serializes select/load/check.
namespace bf2oe_ai_route {
using Identity = bf2oe_ai_identity::Identity;
static const Identity v022Identity={1544192,
    {0xe8,0x96,0x3a,0xe2,0x58,0xbf,0x97,0xab,0x98,0x58,0x94,0x92,0x85,0xd4,0x1e,0x79,
     0x85,0xab,0xf6,0x4c,0x9a,0x90,0x1a,0x48,0xf2,0x78,0x84,0xf4,0xe1,0x62,0xcb,0x81},0x241d0,0x24630};

static const Identity asyncBridgeIdentity={BF2OE_AI_BRIDGE_FILE_BYTES,
    {BF2OE_AI_BRIDGE_SHA256_BYTES},BF2OE_AI_BRIDGE_INIT_RVA,BF2OE_AI_BRIDGE_DEINIT_RVA};
static const Identity& selected_identity(bool bridgeRequested) {return bridgeRequested?asyncBridgeIdentity:v022Identity;}
static bool same_identity(const Identity& a,const Identity& b) {
    return a.bytes==b.bytes&&a.initRva==b.initRva&&a.deinitRva==b.deinitRva&&bf2oe_ai_config::equal(a.digest,b.digest,32);
}
// Passive, borrowed binding at successful load-verification time ONLY. Not a
// live resolver, owning module reference, descriptor publication or readiness.
// A future consumer must revalidate PID/creation, module path/file identity and
// loaded module bounds under admission locks before using these RVAs.
struct PrivateBinding { HMODULE module; DWORD imageBytes,controlRva,dataRva; Identity identity; };
static PrivateBinding verified_binding(HMODULE module,const Identity& identity) {
    PrivateBinding b={};
    if(module&&same_identity(identity,asyncBridgeIdentity)) {
        b.module=module;b.imageBytes=BF2OE_AI_BRIDGE_IMAGE_BYTES;b.controlRva=BF2OE_AI_BRIDGE_CONTROL_RVA;b.dataRva=BF2OE_AI_BRIDGE_DATA_RVA;b.identity=identity;
    }
    return b;
}

class Sha256 {
    DWORD h[8],used,totalLow,totalHigh; BYTE block[64];
    static DWORD rotate(DWORD x,DWORD n){return (x>>n)|(x<<(32-n));}
    void compress() {
        static const DWORD k[64]={
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        DWORD w[64];
        for(DWORD i=0;i<16;++i)w[i]=(DWORD(block[i*4])<<24)|(DWORD(block[i*4+1])<<16)|(DWORD(block[i*4+2])<<8)|block[i*4+3];
        for(DWORD i=16;i<64;++i) {
            const DWORD a=w[i-15],b=w[i-2];
            w[i]=w[i-16]+(rotate(a,7)^rotate(a,18)^(a>>3))+w[i-7]+(rotate(b,17)^rotate(b,19)^(b>>10));
        }
        DWORD a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],v=h[7];
        for(DWORD i=0;i<64;++i) {
            const DWORD t=v+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^((~e)&g))+k[i]+w[i];
            const DWORD u=(rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&b)^(a&c)^(b&c));
            v=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+u;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=v;
    }
public:
    void initialize() {
        h[0]=0x6a09e667;h[1]=0xbb67ae85;h[2]=0x3c6ef372;h[3]=0xa54ff53a;
        h[4]=0x510e527f;h[5]=0x9b05688c;h[6]=0x1f83d9ab;h[7]=0x5be0cd19;
        used=0;totalLow=0;totalHigh=0;
    }
    void update(const BYTE* bytes,DWORD count) {
        const DWORD prior=totalLow;totalLow+=count;if(totalLow<prior)++totalHigh;
        for(DWORD i=0;i<count;++i){block[used++]=bytes[i];if(used==64){compress();used=0;}}
    }
    void finish(BYTE* digest) {
        const DWORD bitsLow=totalLow<<3,bitsHigh=(totalHigh<<3)|(totalLow>>29);
        block[used++]=0x80;
        if(used>56){while(used<64)block[used++]=0;compress();used=0;}
        while(used<56)block[used++]=0;
        for(DWORD i=0;i<4;++i){block[56+i]=BYTE(bitsHigh>>(24-i*8));block[60+i]=BYTE(bitsLow>>(24-i*8));}
        compress();
        for(DWORD i=0;i<8;++i)for(DWORD j=0;j<4;++j)digest[i*4+j]=BYTE(h[i]>>(24-j*8));
    }
};

struct Operations {
    decltype(&::CreateFileW) createFile;
    decltype(&::ReadFile) readFile;
    decltype(&::GetFileInformationByHandle) fileInformation;
    decltype(&::CloseHandle) closeHandle;
    decltype(&::CreateToolhelp32Snapshot) snapshot;
    decltype(&::Module32FirstW) moduleFirst;
    decltype(&::Module32NextW) moduleNext;
    decltype(&::GetCurrentProcessId) processId;
    decltype(&::GetModuleFileNameW) moduleFilename;
    decltype(&::CompareStringOrdinal) compareOrdinal;
    decltype(&::GetProcAddress) procedure;
    decltype(&::LoadLibraryW) loadW;
    decltype(&::LoadLibraryExW) loadExW;
    decltype(&::FreeLibrary) freeLibrary;
    decltype(&::GetModuleHandleExW) moduleHandleEx;
    decltype(&::GetLastError) getError;
    decltype(&::SetLastError) setError;
    bf2oe_ai_config::Operations configOperations;
};
// Borrowed observation. Engine retains every accepted LoadLibrary reference and
// its init/deinit/FreeLibrary sequence. The bridge additionally binds its main-image
// lifecycle; a releasable session reference is deferred until true MapReady.
struct State { HMODULE acceptedModule; BY_HANDLE_FILE_INFORMATION acceptedFile; WCHAR pathScratch[32768]; bf2oe_ai_config::State configuration; };
enum class RejectReason { None, APIsUnavailable, InvalidPath, FileOpen, FileInformation,
    FileSize, FileRead, HashMismatch, ModuleEnumeration, PreloadedConflict,
    LoadFailure, LoadedPath, LoadedFile, MissingExport, ExportAddress, Configuration, ModuleLifecycle, ControllerStart };
struct Result { HMODULE module; DWORD error,cleanupError; RejectReason reason; bool firstLoad; bool beforeModuleLoad; PrivateBinding privateBinding; };
typedef bool (*BeforeModuleLoad)(void* context);
enum class ProductRouteChoice { TrustedV022, AsyncBridge, Reject };
static ProductRouteChoice select_product_route(bool asyncRequested,bool fallbackAttempted,bool fallbackActive) {
    if(!asyncRequested)return ProductRouteChoice::TrustedV022;
    if(fallbackAttempted)return fallbackActive?ProductRouteChoice::TrustedV022:ProductRouteChoice::Reject;
    return fallbackActive?ProductRouteChoice::Reject:ProductRouteChoice::AsyncBridge;
}
static bool uses_async_bridge(ProductRouteChoice choice) {
    return choice==ProductRouteChoice::AsyncBridge;
}
static Result reject(RejectReason reason,DWORD error);
static Result pre_load_reject(RejectReason reason,DWORD error) {
    Result r=reject(reason,error);r.beforeModuleLoad=true;return r;
}
static bool no_async_session_or_lease_debt(const bf2oe_ai_session::Snapshot& s) {
    return s.magic==bf2oe_ai_session::AbiMagic&&s.version==bf2oe_ai_session::AbiVersion&&
        s.bytes==sizeof(bf2oe_ai_session::Snapshot)&&s.policy==bf2oe_ai_session::SessionReferencePolicy&&
        s.phase==bf2oe_ai_session::Unbound&&!s.moduleBase&&!s.imageBytes&&!s.anchorRva&&
        bf2oe_ai_session::zero(s.session.module.incarnation)&&bf2oe_ai_session::zero(s.session.nonce)&&
        bf2oe_ai_session::zero(s.lease)&&!s.stopRequested&&!s.retiredLanes&&
        !s.executions[0]&&!s.executions[1]&&!s.ownedModule&&
        s.operation==bf2oe_ai_session::Idle&&bf2oe_ai_session::zero(s.stopRequest);
}
static bool allow_v022_fallback(bool asyncRequested,const Result& failure,bool asyncLoadEntered,
        bool acceptedModule,const bf2oe_ai_session::Snapshot& session) {
    return asyncRequested&&failure.reason!=RejectReason::None&&failure.beforeModuleLoad&&
        !asyncLoadEntered&&!acceptedModule&&no_async_session_or_lease_debt(session);
}
static bool claim_v022_fallback(bool asyncRequested,const Result& failure,bool asyncLoadEntered,
        bool acceptedModule,const bf2oe_ai_session::Snapshot& session,bool& attempted) {
    if(attempted||!allow_v022_fallback(asyncRequested,failure,asyncLoadEntered,acceptedModule,session))return false;
    attempted=true;return true;
}
static const char* reject_reason_name(RejectReason reason) {
    switch(reason) {
    case RejectReason::None:return "AI private identity verified; inventory lazy refresh installed; native initDll remains pending; async service not asserted";
    case RejectReason::APIsUnavailable:return "AI route API resolution rejected";
    case RejectReason::InvalidPath:return "AI main-relative Unicode path rejected";
    case RejectReason::FileOpen:return "AI private DLL open failed";
    case RejectReason::FileInformation:return "AI private DLL file identity rejected";
    case RejectReason::FileSize:return "AI private DLL exact size rejected";
    case RejectReason::FileRead:return "AI private DLL read failed";
    case RejectReason::HashMismatch:return "AI private DLL SHA256 rejected";
    case RejectReason::ModuleEnumeration:return "AI existing-module enumeration rejected";
    case RejectReason::PreloadedConflict:return "AI preloaded same-basename module conflict";
    case RejectReason::LoadFailure:return "AI private native-request load failed";
    case RejectReason::LoadedPath:return "AI actual loaded module path rejected";
    case RejectReason::LoadedFile:return "AI actual loaded module file identity rejected";
    case RejectReason::MissingExport:return "AI required native export missing";
    case RejectReason::ExportAddress:return "AI native export address rejected";
    case RejectReason::ModuleLifecycle:return "AI async verified module lifecycle bind rejected; no async fallback";
    case RejectReason::Configuration:return "AI private startup configuration/cache refresh rejected";
    case RejectReason::ControllerStart:return "AI watcher could not start after bridge identity verification; async module not loaded";
    }
    return "AI route unknown rejection";
}
static bool exact_request(LPCSTR name) {
    if(!name)return false;
    if(name[0]=='.'&&name[1]=='\\')name+=2;
    static const char wanted[]="AIDLL.dll";
    for(DWORD i=0;i<sizeof(wanted);++i){char c=name[i];if(c>='A'&&c<='Z')c=char(c+('a'-'A'));
        char w=wanted[i];if(w>='A'&&w<='Z')w=char(w+('a'-'A'));if(c!=w)return false;}
    return true;
}
static bool native_request(LPCSTR path,const void* caller,HMODULE main) {
    // Q-A23 B420 FF15 LoadLibraryA at static VA54CECF, six bytes long.
    // Matches the actual helper return address; no arbitrary custom AI path.
    return main&&caller==reinterpret_cast<const BYTE*>(main)+0x14ced5&&exact_request(path);
}
static bool ordinary_flags(DWORD flags) {
    return !(flags&(LOAD_LIBRARY_AS_DATAFILE|LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE|LOAD_LIBRARY_AS_IMAGE_RESOURCE|DONT_RESOLVE_DLL_REFERENCES));
}
static DWORD length(const WCHAR* text) {if(!text)return 32768;DWORD n=0;while(n<32768&&text[n])++n;return n;}
static bool prefix(const WCHAR* text,const WCHAR* value) {while(*value)if(*text++!=*value++)return false;return true;}
static bool same_path(const Operations& ops,const WCHAR* a,const WCHAR* b) {
    if(!a||!b)return false;
    const bool au=prefix(a,L"\\\\?\\UNC\\")||(!prefix(a,L"\\\\?\\")&&prefix(a,L"\\\\"));
    const bool bu=prefix(b,L"\\\\?\\UNC\\")||(!prefix(b,L"\\\\?\\")&&prefix(b,L"\\\\"));
    if(au!=bu)return false;
    if(prefix(a,L"\\\\?\\UNC\\"))a+=8;else if(prefix(a,L"\\\\?\\"))a+=4;else if(au)a+=2;
    if(prefix(b,L"\\\\?\\UNC\\"))b+=8;else if(prefix(b,L"\\\\?\\"))b+=4;else if(bu)b+=2;
    const DWORD an=length(a),bn=length(b);if(an>=32768||bn>=32768||!an||an!=bn)return false;
    return ops.compareOrdinal(a,int(an),b,int(bn),TRUE)==CSTR_EQUAL;
}
static bool same_file(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b) {
    return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow&&
        a.nFileSizeHigh==b.nFileSizeHigh&&a.nFileSizeLow==b.nFileSizeLow&&
        a.ftLastWriteTime.dwHighDateTime==b.ftLastWriteTime.dwHighDateTime&&a.ftLastWriteTime.dwLowDateTime==b.ftLastWriteTime.dwLowDateTime;
}
static bool ready(const Operations& p) {
    return p.createFile&&p.readFile&&p.fileInformation&&p.closeHandle&&p.snapshot&&p.moduleFirst&&p.moduleNext&&p.processId&&
        p.moduleFilename&&p.compareOrdinal&&p.procedure&&p.loadW&&p.loadExW&&p.freeLibrary&&p.getError&&p.setError;
}
static void close_file(const Operations& p,HANDLE file,Result& result) {
    if(file!=INVALID_HANDLE_VALUE&&!p.closeHandle(file))result.cleanupError=p.getError();
}
static Result reject(RejectReason reason,DWORD error){Result r={};r.module=nullptr;r.error=error;r.cleanupError=0;r.reason=reason;r.firstLoad=false;return r;}

static Result select_and_load(const Operations& p,State& state,const Identity& identity,const WCHAR* selected,bool ex,HANDLE reserved,DWORD flags,
                              const bf2oe_ai_config::Config& config=bf2oe_ai_config::Config{300,true},
                              BeforeModuleLoad beforeModuleLoad=nullptr,void* beforeModuleLoadContext=nullptr) {
    if(!ready(p))return pre_load_reject(RejectReason::APIsUnavailable,ERROR_PROC_NOT_FOUND);
    const DWORD callerError=p.getError();
    if(!selected||length(selected)>=32768||
       !(prefix(selected,L"\\\\?\\UNC\\")||(prefix(selected,L"\\\\?\\")&&selected[4]&&selected[5]==L':'&&selected[6]==L'\\')))
        return pre_load_reject(RejectReason::InvalidPath,ERROR_BAD_PATHNAME);
    // Keep one read handle denying write/delete throughout hash, module preflight,
    // load and the post-load file join. No silent original/root fallback.
    HANDLE file=p.createFile(selected,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return pre_load_reject(RejectReason::FileOpen,p.getError());
    Result result=reject(RejectReason::None,ERROR_SUCCESS);
    BY_HANDLE_FILE_INFORMATION info;
    if(!p.fileInformation(file,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) {
        result=pre_load_reject(RejectReason::FileInformation,ERROR_INVALID_DATA);close_file(p,file,result);return result;
    }
    if(info.nFileSizeHigh||!bf2oe_ai_identity::matches_size(identity,info.nFileSizeLow)) {
        result=pre_load_reject(RejectReason::FileSize,ERROR_BAD_LENGTH);close_file(p,file,result);return result;
    }
    Sha256 hash;hash.initialize();BYTE bytes[1024];DWORD remaining=identity.bytes;
    while(remaining) {
        DWORD got=0,want=remaining<sizeof(bytes)?remaining:sizeof(bytes);
        if(!p.readFile(file,bytes,want,&got,nullptr)||!got||got>want) {
            result=pre_load_reject(RejectReason::FileRead,p.getError());if(!result.error)result.error=ERROR_READ_FAULT;
            close_file(p,file,result);return result;
        }
        hash.update(bytes,got);remaining-=got;
    }
    BYTE digest[32];hash.finish(digest);
    if(!bf2oe_ai_identity::matches_digest(identity,digest)) {
        result=pre_load_reject(RejectReason::HashMismatch,ERROR_CRC);close_file(p,file,result);return result;
    }
    HANDLE snapshot=INVALID_HANDLE_VALUE;
    // Windows documents ERROR_BAD_LENGTH during changing module lists. Retry
    // only that transient, bounded to three attempts; do not wait indefinitely.
    for(DWORD attempt=0;attempt<3;++attempt) {
        snapshot=p.snapshot(TH32CS_SNAPMODULE,p.processId());
        if(snapshot!=INVALID_HANDLE_VALUE||p.getError()!=ERROR_BAD_LENGTH)break;
    }
    if(snapshot==INVALID_HANDLE_VALUE){result=pre_load_reject(RejectReason::ModuleEnumeration,p.getError());close_file(p,file,result);return result;}
    MODULEENTRY32W entry;entry.dwSize=sizeof(entry);BOOL more=p.moduleFirst(snapshot,&entry);DWORD count=0;bool sawAccepted=false;
    if(!more)result=pre_load_reject(RejectReason::ModuleEnumeration,p.getError());
    while(more&&result.reason==RejectReason::None) {
        if(++count>4096){result=pre_load_reject(RejectReason::ModuleEnumeration,ERROR_BUFFER_OVERFLOW);break;}
        if(p.compareOrdinal(entry.szModule,-1,L"AIDLL.dll",-1,TRUE)==CSTR_EQUAL) {
            const DWORD n=p.moduleFilename(entry.hModule,state.pathScratch,32768);
            if(!n||n>=32768||!same_path(p,state.pathScratch,selected)||entry.hModule!=state.acceptedModule||!same_file(info,state.acceptedFile))
                result=pre_load_reject(RejectReason::PreloadedConflict,ERROR_ALREADY_EXISTS);
            else sawAccepted=true;
        }
        if(result.reason!=RejectReason::None)break;
        more=p.moduleNext(snapshot,&entry);
        if(!more&&p.getError()!=ERROR_NO_MORE_FILES)result=pre_load_reject(RejectReason::ModuleEnumeration,p.getError());
    }
    close_file(p,snapshot,result);
    if(result.reason!=RejectReason::None){close_file(p,file,result);return result;}
    // Start async-only services after exact file/path/hash/module preflight, but
    // before LoadLibrary triggers the verified bridge session bind. Trusted
    // V022 routes pass no callback and never launch an async watcher.
    if(beforeModuleLoad&&!beforeModuleLoad(beforeModuleLoadContext)) {
        result=reject(RejectReason::ControllerStart,ERROR_DLL_INIT_FAILED);
        close_file(p,file,result);return result;
    }
    p.setError(callerError);
    HMODULE module=ex?p.loadExW(selected,reserved,flags):p.loadW(selected);
    const DWORD loaderError=p.getError();
    if(!module){result=reject(RejectReason::LoadFailure,loaderError);close_file(p,file,result);return result;}
    const DWORD n=p.moduleFilename(module,state.pathScratch,32768);
    if(!n||n>=32768||!same_path(p,state.pathScratch,selected))result=reject(RejectReason::LoadedPath,ERROR_INVALID_DLL);
    else {
        HANDLE loaded=p.createFile(state.pathScratch,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        BY_HANDLE_FILE_INFORMATION observed;
        if(loaded==INVALID_HANDLE_VALUE||!p.fileInformation(loaded,&observed)||!same_file(info,observed))result=reject(RejectReason::LoadedFile,ERROR_INVALID_DLL);
        if(loaded!=INVALID_HANDLE_VALUE)close_file(p,loaded,result);
    }
    if(result.reason==RejectReason::None) {
        const FARPROC init=p.procedure(module,"initDll"),deinit=p.procedure(module,"deinitDll");
        if(!init||!deinit)result=reject(RejectReason::MissingExport,ERROR_PROC_NOT_FOUND);
        else if(reinterpret_cast<BYTE*>(init)!=reinterpret_cast<BYTE*>(module)+identity.initRva||
                reinterpret_cast<BYTE*>(deinit)!=reinterpret_cast<BYTE*>(module)+identity.deinitRva)
            result=reject(RejectReason::ExportAddress,ERROR_INVALID_DLL);
    }
    if(result.reason==RejectReason::None&&(same_identity(identity,v022Identity)||same_identity(identity,asyncBridgeIdentity))) {
        // Both explicit production identities have the same 15 configuration /
        // inventory windows. Bridge's 17 static dispatch sites are untouched.
        // Fixture carriers retain their original route-only scope.
        bf2oe_ai_config::State candidate=sawAccepted?state.configuration:bf2oe_ai_config::State{};
        const auto applied=bf2oe_ai_config::apply(module,p.configOperations,candidate,config,sawAccepted);
        if(!applied.okay){result=reject(RejectReason::Configuration,applied.error);result.cleanupError=applied.cleanupError;}
        else {
            // Exact supported identity, after verification and before the engine calls initDll.
            // Consume the same native dirty refresh as its other readers before
            // returning borrowed inventory information. Disk bytes stay exact.
            const auto cache=bf2oe_ai_inventory::apply(module,p.configOperations,sawAccepted);
            if(!cache.okay){result=reject(RejectReason::Configuration,cache.error);result.cleanupError=cache.cleanupError;}
            else state.configuration=candidate;
        }
    }
    if(result.reason==RejectReason::None&&same_identity(identity,asyncBridgeIdentity)) {
        // Identity/config writes completed; the ENGINE load ref still owns image.
        // Bind only. Actual init, inner load success, outer MapReady and ordinary
        // async lease acquisition are distinct later receipts. No PIN/CRT replay.
        const PrivateBinding binding=verified_binding(module,identity);
        bf2oe_ai_session::ModuleToken generation={};
        const bf2oe_ai_session::Word status=BF2OEAiSessionBindVerified(
            bf2oe_ai_session::AbiVersion,
            static_cast<bf2oe_ai_session::Word>(reinterpret_cast<ULONG_PTR>(module)),
            binding.imageBytes,identity.initRva,&generation);
        if(status!=bf2oe_ai_session::Ok)
            result=reject(RejectReason::ModuleLifecycle,ERROR_INVALID_DLL);
    }
    if(result.reason!=RejectReason::None) {
        // Release only this failed-verification acquisition, before native init.
        // Existing engine references and their deinit remain untouched.
        if(!p.freeLibrary(module))result.cleanupError=p.getError();
    } else {
        result.module=module;result.privateBinding=verified_binding(module,identity);result.error=loaderError;result.firstLoad=!sawAccepted;
        state.acceptedModule=module;state.acceptedFile=info;
    }
    close_file(p,file,result);return result;
}
}
