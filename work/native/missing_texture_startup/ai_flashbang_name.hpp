#pragma once

// Extend flashbang eligibility in one AI collision route. Keep the original
// throw flag and the name comparison's existing HIGHLOW operand locations.
namespace bf2oe_ai_flashbang {
static constexpr DWORD thrownCallRva=0x56c07;
static constexpr DWORD thrownGetterRva=0xdfa80;
static constexpr DWORD nameGetterRva=0xdfb10;
static constexpr DWORD comparisonRva=0x56cd9;
static constexpr DWORD stringRva=0x138ddc;
static constexpr DWORD equalitySlotRva=0x12b080;
static constexpr DWORD reverseFindSlotRva=0x12b0e0;
static const char equalityExport[]="??$?8DU?$char_traits@D@std@@V?$allocator@D@1@@std@@YA_NABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@0@PBD@Z";
static const char reverseFindExport[]="?rfind@?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@QBEIPBDII@Z";

enum class PatchState { Unsupported, AlreadyApplied, Applied, Failed };
struct Result { PatchState state; DWORD error; DWORD cleanupError; };

static BYTE __fastcall qualifiesForCollisionEffect(const void* info,void*) {
    // AIDLL WeaponInfo thunks both use its wrapped weapon at +4. This call
    // replaces only the getter used by the collision handler at 0x56C07.
    using IsThrown=BYTE (__thiscall*)(void*);
    using Name=const char* (__thiscall*)(void*);
    auto weapon=*reinterpret_cast<void* const*>(static_cast<const BYTE*>(info)+4);
    auto methods=*reinterpret_cast<const BYTE* const*>(weapon);
    if((*reinterpret_cast<const IsThrown*>(methods+0xa8))(weapon))return 1;
    const char* name=(*reinterpret_cast<const Name*>(methods+0x128))(weapon);
    if(!name)return 0;
    static const char suffix[]="flashbang";
    for(;*name;++name){
        unsigned i=0;
        while(suffix[i]&&name[i]==suffix[i])++i;
        if(!suffix[i])return 1;
    }
    return 0;
}

static Result apply(HMODULE mod,const bf2oe_ai_config::Operations& p,decltype(&::GetProcAddress) lookup) {
    using namespace bf2oe_ai_config;
    Result result={PatchState::Unsupported,ERROR_INVALID_DATA,0};
    if(!mod||!lookup||!p.query||!p.protect||!p.flush||!p.process||!p.error)return result;
    BYTE* base=reinterpret_cast<BYTE*>(mod);
    if(!readable(p,base,0,0x1000)||base[0]!='M'||base[1]!='Z')return result;
    const DWORD peOffset=*reinterpret_cast<const DWORD*>(base+0x3c);
    if(peOffset<0x40||peOffset>0x800)return result;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+peOffset);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||nt->OptionalHeader.SizeOfImage<stringRva+16)return result;
    if(!readable(p,base,equalitySlotRva,4)||!readable(p,base,reverseFindSlotRva,4))return result;
    const auto equality=*reinterpret_cast<const FARPROC*>(base+equalitySlotRva);
    const auto reverseFind=*reinterpret_cast<const FARPROC*>(base+reverseFindSlotRva);
    if(!equality||!reverseFind)return result;
    // A mod can already have another MSVCP71.dll mapped by name. Verify the
    // exact string exports from the module that owns the engine's IAT target.
    MEMORY_BASIC_INFORMATION crt{};
    if(p.query(reinterpret_cast<LPCVOID>(equality),&crt,sizeof(crt))!=sizeof(crt)||
       crt.Type!=MEM_IMAGE||crt.State!=MEM_COMMIT||!crt.AllocationBase||
       (crt.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return result;
    const auto linkedCrt=static_cast<HMODULE>(crt.AllocationBase);
    if(lookup(linkedCrt,equalityExport)!=equality||lookup(linkedCrt,reverseFindExport)!=reverseFind)return result;
    const BYTE prefix[]={0xdf,0xe0,0xf6,0xc4,0x41,0x75,0x47};
    const BYTE suffix[]={0x8b,0x4c,0x24,0x3c,0x8b,0x16,0x51,0x8b,0xce,0xff,0x52,0x1c};
    const BYTE thrownPrefix[]={0x8b,0xce};
    const BYTE thrownSuffix[]={0x84,0xc0,0x0f,0x84,0x16,0x01,0x00,0x00,0x8b,0xce};
    const BYTE thrownGetter[]={0x8b,0x49,4,0x8b,0x01,0xff,0xa0,0xa8,0,0,0};
    const BYTE nameGetter[]={0x8b,0x49,4,0x8b,0x01,0xff,0xa0,0x28,0x01,0,0};
    BYTE thrownBefore[]={0xe8,0,0,0,0},thrownAfter[]={0xe8,0,0,0,0};
    constexpr DWORD thrownReturnRva=thrownCallRva+sizeof(thrownBefore);
    word(thrownBefore+1,thrownGetterRva-thrownReturnRva);
    word(thrownAfter+1,DWORD(qualifiesForCollisionEffect)-DWORD(base+thrownReturnRva));
    static const BYTE literal[]="nshgr_flashbang";
    BYTE before[]={
        0x8d,0x44,0x24,0x18,0x68,0,0,0,0,0x50,0xc6,0x44,0x24,0x44,0,
        0xff,0x15,0,0,0,0,0x83,0xc4,8,0x84,0xc0,0x74,5,0xc6,0x44,0x24,0x3c,1
    };
    BYTE after[]={
        // Push count, npos and the existing literal's "flashbang" suffix.
        0x6a,9,0x6a,0xff,0x68,0,0,0,0,0x8d,0x4c,0x24,0x24,0x90,0x90,
        // The thiscall rfind pops its three arguments. Write the original
        // result byte from its returned index without touching other locals.
        0xff,0x15,0,0,0,0,0x33,0xd2,0x83,0xf8,0xff,0x0f,0x95,0xc2,0x88,0x54,0x24,0x3c
    };
    static_assert(sizeof(before)==33&&sizeof(after)==sizeof(before),"flashbang comparison contract");
    word(before+5,DWORD(base)+stringRva);word(before+17,DWORD(base)+equalitySlotRva);
    word(after+5,DWORD(base)+stringRva+6);word(after+17,DWORD(base)+reverseFindSlotRva);
    if(!window(p,base,thrownCallRva-sizeof(thrownPrefix),thrownPrefix,sizeof(thrownPrefix))||
       !window(p,base,thrownReturnRva,thrownSuffix,sizeof(thrownSuffix))||
       !window(p,base,thrownGetterRva,thrownGetter,sizeof(thrownGetter))||
       !window(p,base,nameGetterRva,nameGetter,sizeof(nameGetter))||
       !window(p,base,comparisonRva-sizeof(prefix),prefix,sizeof(prefix))||
       !window(p,base,comparisonRva+sizeof(before),suffix,sizeof(suffix))||
       !window(p,base,stringRva,literal,sizeof(literal)))return result;
    if(window(p,base,thrownCallRva,thrownAfter,sizeof(thrownAfter))&&
       window(p,base,comparisonRva,after,sizeof(after)))return {PatchState::AlreadyApplied,0,0};
    if(!window(p,base,thrownCallRva,thrownBefore,sizeof(thrownBefore))||
       !window(p,base,comparisonRva,before,sizeof(before)))return result;
    BYTE* gate=base+thrownCallRva;
    BYTE* name=base+comparisonRva;
    // The two writes are on the same page in the supported images.
    constexpr SIZE_T span=comparisonRva+sizeof(after)-thrownCallRva;
    static_assert((thrownCallRva>>12)==((thrownCallRva+span-1)>>12),"flashbang patch page");
    DWORD originalProtection=0;
    if(!p.protect(gate,span,PAGE_EXECUTE_READWRITE,&originalProtection))
        return {PatchState::Failed,last(p),0};
    copy(name,after,sizeof(after));
    copy(gate,thrownAfter,sizeof(thrownAfter));
    DWORD ignored=0;
    if(p.flush(p.process(),gate,span)&&p.protect(gate,span,originalProtection,&ignored))
        return {PatchState::Applied,0,0};
    result={PatchState::Failed,last(p),0};
    // On either failed operation the page is still writable. Restore the
    // original call before trying to restore the original protection again.
    copy(gate,thrownBefore,sizeof(thrownBefore));
    copy(name,before,sizeof(before));
    if(!p.flush(p.process(),gate,span))result.cleanupError=last(p);
    if(!p.protect(gate,span,originalProtection,&ignored))result.cleanupError=last(p);
    return result;
}
}
