#pragma once
#include "../missing_texture/missing_texture_runtime.hpp"
#include "../action_core/RendererImageContract.hpp"

namespace particle_gas { namespace renderer_hooks {
using ReadRange=bf2oe_renderer_image::ReadRange;
using PlatformOps=bf2oe_missing_texture::PlatformOps;
using Notify=void(__cdecl*)();
struct Callbacks { Notify begin,end; };
enum class Status : DWORD { Detached,Active,Rejected,PublishedUnconfirmed };

// Entry/exit callbacks are permanent-EXE integer-only/intrinsic functions.
// They must not throw or touch x87/SSE state. The thunk preserves all GPRs and
// flags around each callback, including the native EDX:EAX return value.
struct Entry {
    DWORD rva,prefix,argumentBytes,checkBytes;
    BYTE original[32];
};
static const Entry entries[]={
    {0xd4320,9,4,32,{0x55,0x8b,0xec,0x81,0xec,0xf8,0,0,0,0x53,0x8b,0xd9,0x80,0xbb,0x92,0x8c,0,0,0,0x57,0x75,0x05,0xe8,0x15,0xfb,0xff,0xff,0x8b,0x7d,0x08,0x85,0xff}},
    {0xd4ff0,5,0,32,{0x55,0x8b,0xec,0x51,0x56,0x8b,0xf1,0x80,0xbe,0x92,0x8c,0,0,0,0x0f,0x84,0x53,0x02,0,0,0x8b,0x06,0x53,0x57,0xff,0x50,0x24,0x8b,0xce,0xc6,0x86,0x92}},
    {0x1791a0,6,4,16,{0x55,0x8b,0xec,0x8b,0x45,0x08,0x89,0x81,0x6c,0x02,0,0,0x5d,0xc2,0x04,0}},
    {0x17a240,6,4,16,{0x55,0x8b,0xec,0x8b,0x45,0x08,0x89,0x81,0x1c,0x02,0,0,0x5d,0xc2,0x04,0}},
    {0x181340,6,4,16,{0x55,0x8b,0xec,0x8b,0x45,0x08,0x89,0x81,0x34,0x02,0,0,0x5d,0xc2,0x04,0}},
    {0x1870a0,6,4,16,{0x55,0x8b,0xec,0x8b,0x45,0x08,0x89,0x81,0x8c,0x01,0,0,0x5d,0xc2,0x04,0}},
    {0x179140,6,4,16,{0x55,0x8b,0xec,0x8b,0x45,0x08,0x89,0x81,0x60,0x02,0,0,0x5d,0xc2,0x04,0}}
};
enum : DWORD { Count=sizeof(entries)/sizeof(entries[0]),Stride=128,TrampolineOffset=64,CodeBytes=Count*Stride };
// Volatile destinations keep these tiny patch-code loops freestanding rather
// than letting current MSVC lower them to CRT memcpy/memset dispatch helpers.
static void copy(BYTE* out,const BYTE* in,DWORD count) { volatile BYTE* destination=out;for(DWORD i=0;i<count;++i)destination[i]=in[i]; }
static bool same(const BYTE* a,const BYTE* b,DWORD count) { for(DWORD i=0;i<count;++i)if(a[i]!=b[i])return false;return true; }
static void word(BYTE* out,DWORD value) { out[0]=BYTE(value);out[1]=BYTE(value>>8);out[2]=BYTE(value>>16);out[3]=BYTE(value>>24); }
static void branch(BYTE* out,BYTE opcode,DWORD source,DWORD target) { out[0]=opcode;word(out+1,target-source-5); }
static void patch(BYTE* out,DWORD source,DWORD target,DWORD bytes) {
    volatile BYTE* destination=out;for(DWORD i=0;i<bytes;++i)destination[i]=0x90;
    branch(out,0xe9,source,target);
}
static DWORD notify(BYTE* out,Notify fn) {
    out[0]=0x9c;out[1]=0x60;out[2]=0xb8;word(out+3,reinterpret_cast<DWORD>(fn));
    out[7]=0xff;out[8]=0xd0;out[9]=0x61;out[10]=0x9d;return 11;
}
static bool buildThunk(BYTE* out,DWORD address,DWORD target,const Entry& entry,Callbacks callbacks) {
    if(!out||!callbacks.begin||!callbacks.end||entry.prefix<5||entry.prefix>32||
       (entry.argumentBytes!=0&&entry.argumentBytes!=4))return false;
    volatile BYTE* destination=out;for(DWORD i=0;i<Stride;++i)destination[i]=0xcc;
    DWORD used=notify(out,callbacks.begin);
    if(entry.argumentBytes){out[used++]=0xff;out[used++]=0x74;out[used++]=0x24;out[used++]=0x04;}
    branch(out+used,0xe8,address+used,address+TrampolineOffset);used+=5;
    used+=notify(out+used,callbacks.end);
    if(entry.argumentBytes){out[used++]=0xc2;out[used++]=0x04;out[used++]=0;}else out[used++]=0xc3;
    copy(out+TrampolineOffset,entry.original,entry.prefix);
    branch(out+TrampolineOffset+entry.prefix,0xe9,address+TrampolineOffset+entry.prefix,target+entry.prefix);
    return used<TrampolineOffset;
}
static bool profile(HMODULE module,ReadRange reader,bf2oe_renderer_image::View& image) {
    using namespace bf2oe_renderer_image;
    if(safeInspect(module,image,reader)!=Accepted)return false;
    const CheckRange check{image,module,reader};
    for(DWORD i=0;i<Count;++i) {
        const Entry& entry=entries[i];
        if(!check(entry.rva,entry.checkBytes,bf2oe_renderer::Code)||
           !same(image.base+entry.rva,entry.original,entry.checkBytes))return false;
    }
    static const DWORD slots[][2]={{0x14,0xd4320},{0x24,0xd4da0},{0x28,0xd56d0},
        {0x2c,0xd4ea0},{0x38,0xd7ad0},{0x40,0xd7b00},{0x44,0xd7ee0}};
    if(!check(0x219978,0x48,bf2oe_renderer::Readable)||
       !check(0xd7ad0,4,bf2oe_renderer::Code))return false;
    static const BYTE getter[]={0x8d,0x41,0x10,0xc3};
    if(!same(image.base+0xd7ad0,getter,4))return false;
    for(const auto& slot:slots)if(read32(image.base+0x219978+slot[0])!=reinterpret_cast<DWORD>(module)+slot[1])return false;
    static const DWORD gas[][3]={{0x21f300,0x177890,0x26c},{0x21f898,0x17a250,0x21c},
        {0x21fdd4,0x181350,0x234},{0x220150,0x11fbf0,0x18c},{0x21f5b8,0x179150,0x260}};
    for(DWORD i=0;i<5;++i) {
        const DWORD* g=gas[i];
        if(!check(g[0]+0x12c,8,bf2oe_renderer::Readable)||!check(g[1],7,bf2oe_renderer::Code))return false;
        if(read32(image.base+g[0]+0x12c)!=reinterpret_cast<DWORD>(module)+entries[i+2].rva||
           read32(image.base+g[0]+0x130)!=reinterpret_cast<DWORD>(module)+g[1])return false;
        const BYTE* fn=image.base+g[1];
        if(fn[0]!=0x8b||fn[1]!=0x81||read32(fn+2)!=g[2]||fn[6]!=0xc3)return false;
    }
    return true;
}

// Attach/detach run only on the existing ordinary loader observer, before any
// engine owner can execute the target code. This is not concurrent hotpatching.
// Generated code and callbacks remain process-resident. Detach only revokes
// cache admission; it never waits, calls a stale trampoline or frees code that
// a module still references. It does not promise actual DLL unload.
struct Hooks {
    HMODULE module;
    BYTE* code;
    Callbacks callbacks;
    Status status;
    bool publicationConfirmed;
    bool ready() const { return status==Status::Active; }
    void detach(HMODULE dropping) { if(dropping==module&&status!=Status::PublishedUnconfirmed)status=Status::Detached; }
    bool attach(HMODULE candidate,const PlatformOps& ops,ReadRange reader,Callbacks notices) {
        status=Status::Rejected;
        if(!candidate||!reader||!notices.begin||!notices.end||
           !ops.VirtualAlloc||!ops.VirtualFree||!ops.VirtualProtect||!ops.FlushInstructionCache||!ops.GetCurrentProcess)return false;
        // Re-observation can follow FreeLibrary that merely decremented a DLL
        // reference. Recognize our complete current patch before native guards.
        if(candidate==module&&code) {
            DWORD matches=0;
            for(DWORD i=0;i<Count;++i) {
                const Entry& entry=entries[i];BYTE expected[32];
                patch(expected,reinterpret_cast<DWORD>(candidate)+entry.rva,reinterpret_cast<DWORD>(code)+i*Stride,entry.prefix);
                const BYTE* at=reinterpret_cast<const BYTE*>(candidate)+entry.rva;
                if(reader(candidate,at,entry.prefix)&&same(at,expected,entry.prefix))++matches;
            }
            if(matches) {
                if(matches!=Count||callbacks.begin!=notices.begin||callbacks.end!=notices.end)return false;
                if(!publicationConfirmed){status=Status::PublishedUnconfirmed;return false;}
                status=Status::Active;return true;
            }
        }
        bf2oe_renderer_image::View image={};
        if(!profile(candidate,reader,image))return false;
        BYTE* fresh=static_cast<BYTE*>(ops.VirtualAlloc(nullptr,CodeBytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
        if(!fresh)return false;
        for(DWORD i=0;i<Count;++i)if(!buildThunk(fresh+i*Stride,reinterpret_cast<DWORD>(fresh)+i*Stride,
            reinterpret_cast<DWORD>(candidate)+entries[i].rva,entries[i],notices)) {
            ops.VirtualFree(fresh,0,MEM_RELEASE);return false;
        }
        DWORD ignored=0;
        if(!ops.VirtualProtect(fresh,CodeBytes,PAGE_EXECUTE_READ,&ignored)||
           !ops.FlushInstructionCache(ops.GetCurrentProcess(),fresh,CodeBytes)) {
            ops.VirtualFree(fresh,0,MEM_RELEASE);return false;
        }
        // Preserve each target's protection. None of these seven prefixes spans
        // a page. Different entries may share one page, so undo in reverse order.
        DWORD old[Count];DWORD prepared=0;
        for(;prepared<Count;++prepared)if(!ops.VirtualProtect(reinterpret_cast<BYTE*>(candidate)+entries[prepared].rva,
            entries[prepared].prefix,PAGE_EXECUTE_READWRITE,&old[prepared]))break;
        bool accepted=prepared==Count;
        if(accepted)for(DWORD i=0;i<Count;++i)if(!same(image.base+entries[i].rva,entries[i].original,entries[i].checkBytes))accepted=false;
        if(!accepted) {
            while(prepared){const DWORD i=--prepared;ops.VirtualProtect(reinterpret_cast<BYTE*>(candidate)+entries[i].rva,entries[i].prefix,old[i],&ignored);}
            ops.VirtualFree(fresh,0,MEM_RELEASE);return false;
        }
        // All preconditions, code and writable pages exist before first publish.
        module=candidate;code=fresh;callbacks=notices;publicationConfirmed=false;
        for(DWORD i=0;i<Count;++i) {
            BYTE expected[32];patch(expected,reinterpret_cast<DWORD>(candidate)+entries[i].rva,
                reinterpret_cast<DWORD>(fresh)+i*Stride,entries[i].prefix);
            copy(reinterpret_cast<BYTE*>(candidate)+entries[i].rva,expected,entries[i].prefix);
        }
        bool confirmed=true;
        while(prepared){const DWORD i=--prepared;if(!ops.VirtualProtect(reinterpret_cast<BYTE*>(candidate)+entries[i].rva,entries[i].prefix,old[i],&ignored))confirmed=false;}
        for(DWORD i=0;i<Count;++i)if(!ops.FlushInstructionCache(ops.GetCurrentProcess(),
            reinterpret_cast<BYTE*>(candidate)+entries[i].rva,entries[i].prefix))confirmed=false;
        publicationConfirmed=confirmed;status=confirmed?Status::Active:Status::PublishedUnconfirmed;
        return confirmed;
    }
};
static_assert(sizeof(void*)==4,"particle mutation thunks target PE32/i386");
} } // namespace particle_gas::renderer_hooks
