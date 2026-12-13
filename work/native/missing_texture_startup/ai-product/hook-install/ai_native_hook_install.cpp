#include "ai_native_hook_install.hpp"
#if !defined(_MSC_VER) || !defined(_M_IX86)
#error This file is built with MSVC x86 into the MAIN image startup carrier.
#endif

extern "C" {
// Producer must copy this exported data along with the startup carrier. The
// stamping script writes the complete final-build identity. An unstamped build
// fails closed: zero imageBytes/recordRva is never accepted.
volatile bf2oe_ai_transition::FinalBuildRecord BF2OEAiHookFinalBuild = {
    {'B','F','2','O','E','A','I','H','O','O','K','M','E','T','A','1'},
    {0x31484941u,1,80,0,0,0,0,0,0,0,0,0,{0}}
};
}
namespace bf2oe_ai_transition {
using namespace bf2oe_ai_hook_install;
namespace {
bool image_range(Word base,Word bytes,Word at,Word n) noexcept {
    return at>=base && range(bytes,at-base,n);
}
bool readable(const InstallOperations& o,Word at,Word bytes,bool executable=false) noexcept {
    if(!bytes || bytes>UINT32_MAX-at) return false;
    Word cursor=at,end=at+bytes;
    while(cursor<end) {
        MEMORY_BASIC_INFORMATION information{};
        if(o.query(reinterpret_cast<const void*>(cursor),&information,sizeof(information))!=sizeof(information) ||
           information.State!=MEM_COMMIT || (information.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
        const DWORD protection=information.Protect&0xffu;
        const bool exec=protection==PAGE_EXECUTE||protection==PAGE_EXECUTE_READ||
            protection==PAGE_EXECUTE_READWRITE||protection==PAGE_EXECUTE_WRITECOPY;
        const bool read=protection==PAGE_READONLY||protection==PAGE_READWRITE||
            protection==PAGE_WRITECOPY||exec;
        if(!read || (executable&&!exec)) return false;
        const ULONG_PTR region=reinterpret_cast<ULONG_PTR>(information.BaseAddress);
        if(region>cursor || information.RegionSize>UINT32_MAX-region) return false;
        const Word next=static_cast<Word>(region+information.RegionSize);
        if(next<=cursor) return false;
        cursor=next<end?next:end;
    }
    return true;
}
bool metadata_matches(const InstallOperations& o,const FinalBuildIdentity& expected,Word base) noexcept {
    if(expected.magic!=0x31484941u||expected.version!=1||expected.bytes!=sizeof(FinalBuildIdentity)||
       expected.imageBase!=base||base!=0x400000u||expected.imageBytes<0x5a4d9cu||
       expected.imageBytes>UINT32_MAX-base||expected.checksumPolicy!=0||expected.sectionCount==0||expected.sectionCount>96||
       expected.optionalHeaderBytes!=sizeof(IMAGE_OPTIONAL_HEADER32)||
       !range(expected.imageBytes,expected.recordRva,sizeof(FinalBuildRecord))) return false;
    bool tag=false;for(Word i=0;i<32;++i) tag=tag||expected.buildTag[i]!=0;
    if(!tag||!readable(o,base,0x1000)||!readable(o,base+expected.recordRva,sizeof(FinalBuildRecord))) return false;
    const IMAGE_DOS_HEADER* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<static_cast<LONG>(sizeof(IMAGE_DOS_HEADER))||
       static_cast<Word>(dos->e_lfanew)>0x1000-sizeof(IMAGE_NT_HEADERS32)) return false;
    const IMAGE_NT_HEADERS32* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->FileHeader.NumberOfSections!=expected.sectionCount||nt->FileHeader.TimeDateStamp!=expected.timeDateStamp||
       nt->FileHeader.SizeOfOptionalHeader!=expected.optionalHeaderBytes||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->OptionalHeader.ImageBase!=expected.imageBase||nt->OptionalHeader.SizeOfImage!=expected.imageBytes||
       nt->OptionalHeader.AddressOfEntryPoint!=expected.entryRva||
       nt->OptionalHeader.SizeOfHeaders!=expected.headerBytes) return false;
    const FinalBuildRecord* record=reinterpret_cast<const FinalBuildRecord*>(base+expected.recordRva);
    const unsigned char marker[16]={'B','F','2','O','E','A','I','H','O','O','K','M','E','T','A','1'};
    if(!equal(record->marker,marker,16)||
       !equal(reinterpret_cast<const unsigned char*>(&record->identity),
              reinterpret_cast<const unsigned char*>(&expected),sizeof(expected))) return false;
    // Secondary critical windows are never changed by this installer. They tie
    // safe exits, native success and object validation to the proven build.
    struct Window { Word rva,n;unsigned char bytes[16]; };
    static const Window windows[]={
        {0x00c133,16,{0x8d,0x4d,0xec,0xe8,0xd5,0xc3,0xff,0xff,0x5e,0x5b,0x8b,0xe5,0x5d,0xc2,0x14,0x00}},
        {0x0dc6b0,4,{0x5d,0xc2,0x04,0x00}},
        {0x0cf048,10,{0xc7,0x87,0x00,0x01,0x00,0x00,0x02,0x00,0x00,0x00}},
        {0x040510,6,{0xa0,0x81,0x43,0x9a,0x00,0xc3}},
        {0x14cee1,6,{0xff,0x15,0x4c,0xf1,0x87,0x00}},
        {0x14cef2,7,{0xff,0xd0,0x83,0xc4,0x04,0x84,0xc0}},
        {0x14cdcc,6,{0xff,0x15,0x7c,0xf1,0x87,0x00}},
        {0x14cefc,6,{0xff,0x15,0x7c,0xf1,0x87,0x00}},
        {0x14cdc9,2,{0xff,0xd0}}
    };
    for(Word i=0;i<sizeof(windows)/sizeof(windows[0]);++i)
        if(!range(expected.imageBytes,windows[i].rva,windows[i].n)||
           !readable(o,base+windows[i].rva,windows[i].n,true)||
           !equal(reinterpret_cast<const unsigned char*>(base+windows[i].rva),windows[i].bytes,windows[i].n)) return false;
    return true;
}
class Win32Transaction {
    const InstallOperations& o_;const NativeCallbacks& callbacks_;const CleanupHookBinding& cleanup_;
    Word base_,error_=0;bool mapConfigured_=false,cleanupConfigured_=false;
    bool failed() noexcept {error_=o_.error();if(!error_)error_=ERROR_GEN_FAILURE;return false;}
public:
    Win32Transaction(const InstallOperations& o,const NativeCallbacks& callbacks,
        const CleanupHookBinding& cleanup,Word base) noexcept:o_(o),callbacks_(callbacks),cleanup_(cleanup),base_(base){}
    Word error() const noexcept{return error_;}
    bool read(Word at,unsigned char* out,Word bytes) noexcept {
        if(!readable(o_,at,bytes)) {error_=ERROR_INVALID_ADDRESS;return false;}
        const volatile unsigned char* p=reinterpret_cast<const volatile unsigned char*>(at);
        for(Word i=0;i<bytes;++i)out[i]=p[i];
        return true;
    }
    bool write(Word at,const unsigned char* in,Word bytes) noexcept {
        volatile unsigned char* p=reinterpret_cast<volatile unsigned char*>(at);
        for(Word i=0;i<bytes;++i)p[i]=in[i];
        return true;
    }
    Word allocate(Word bytes) noexcept {
        void* result=o_.allocate(nullptr,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(!result)failed();
        return reinterpret_cast<Word>(result);
    }
    bool free(Word at) noexcept {return o_.free(reinterpret_cast<void*>(at),0,MEM_RELEASE)!=FALSE||failed();}
    bool executable(Word at,Word bytes) noexcept {DWORD old=0;return o_.protect(reinterpret_cast<void*>(at),bytes,PAGE_EXECUTE_READ,&old)!=FALSE||failed();}
    bool writable(Word at,Word bytes,Word& old) noexcept {
        DWORD previous=0;if(!o_.protect(reinterpret_cast<void*>(at),bytes,PAGE_EXECUTE_READWRITE,&previous))return failed();
        old=previous;return true;
    }
    bool protect(Word at,Word bytes,Word old) noexcept {DWORD ignored=0;return o_.protect(reinterpret_cast<void*>(at),bytes,old,&ignored)!=FALSE||failed();}
    bool flush(Word at,Word bytes) noexcept {return o_.flush(o_.process(),reinterpret_cast<const void*>(at),bytes)!=FALSE||failed();}
    bool configure(Word load,Word cleanup) noexcept {
        if(!configure_native_hooks(callbacks_,base_,reinterpret_cast<OriginalServerLoad>(load))) {error_=ERROR_INVALID_DATA;return false;}
        mapConfigured_=true;
        if(!cleanup_.configure(cleanup_.context,cleanup)) {
            cleanup_.reset(cleanup_.context);reset_native_hooks_before_publish();mapConfigured_=false;
            error_=ERROR_INVALID_DATA;return false;
        }
        cleanupConfigured_=true;return true;
    }
    void reset() noexcept {
        if(cleanupConfigured_)cleanup_.reset(cleanup_.context);
        if(mapConfigured_)reset_native_hooks_before_publish();
        cleanupConfigured_=mapConfigured_=false;
    }
};
}
bool read_final_build_identity(FinalBuildIdentity& out) noexcept {
    const volatile unsigned char* source=reinterpret_cast<const volatile unsigned char*>(&BF2OEAiHookFinalBuild.identity);
    unsigned char* destination=reinterpret_cast<unsigned char*>(&out);
    for(Word i=0;i<sizeof(out);++i)destination[i]=source[i];
    return out.magic==0x31484941u&&out.version==1&&out.bytes==sizeof(out)&&out.recordRva!=0;
}
Report install_native_hooks(const InstallOperations& operations,const FinalBuildIdentity& identity,
    const NativeCallbacks& callbacks,const CleanupHookBinding& cleanup,Word imageBase) noexcept {
    Report rejected{NotAttempted,Validate,ERROR_INVALID_DATA,UINT32_MAX,0};
    if(!operations.complete()||!cleanup.target||!cleanup.configure||!cleanup.reset||
       !metadata_matches(operations,identity,imageBase))return rejected;
    Targets targets{{reinterpret_cast<Word>(&BF2OE_Transition_PopShim),
        reinterpret_cast<Word>(&BF2OE_Transition_RotationShim),
        reinterpret_cast<Word>(&BF2OE_Transition_LoadShim),
        reinterpret_cast<Word>(&BF2OE_Transition_SafeTickShim),cleanup.target}};
    for(Word i=0;i<HookCount;++i)
        if(!image_range(imageBase,identity.imageBytes,targets.address[i],1)||
           !readable(operations,targets.address[i],1,true)||
           !readable(operations,imageBase+Sites[i].rva,Sites[i].bytes,true))return rejected;
    Win32Transaction transaction(operations,callbacks,cleanup,imageBase);
    return install(transaction,imageBase,identity.imageBytes,targets);
}
} // namespace bf2oe_ai_transition
