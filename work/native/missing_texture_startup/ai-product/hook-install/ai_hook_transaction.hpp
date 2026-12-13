#pragma once
#include <stdint.h>
#include <stddef.h>

// Fixed supported product seams. NOT a general detour engine. Install only in
// the main-image startup carrier, before invoking the original game WinMain.
namespace bf2oe_ai_hook_install {
typedef uint32_t Word;
enum : Word { HookCount=5, TrampolineBytes=32, LoadTrampolineOffset=0, CleanupTrampolineOffset=16 };
enum Outcome : Word { NotAttempted=0, Installed=1, CleanRollback=2, RestartRequired=3 };
enum Stage : Word { Validate=1, Allocate=2, BuildTrampolines=3, Configure=4,
    MakeWritable=5, Publish=6, Flush=7, RestoreProtection=8, Rollback=9, Complete=10 };
struct Report { Word outcome, stage, error, failedSite, trampoline; };
struct Site { Word rva, bytes; unsigned char expected[10]; };
static const Site Sites[HookCount] = {
    {0x00bddbu,5,{0xff,0x52,0x28,0x84,0xc0}},
    {0x0dc66eu,10,{0xc7,0x81,0xe8,0x02,0x00,0x00,0x00,0x3c,0x1c,0x46}},
    {0x0cea60u,9,{0x55,0x8b,0xec,0x81,0xec,0xac,0x01,0x00,0x00}},
    {0x00cff9u,5,{0xe8,0x12,0x35,0x03,0x00}},
    {0x40f4d0u,6,{0x56,0x8b,0xf1,0x8b,0x46,0x08}}
};
struct Targets { Word address[HookCount]; };
inline bool range(Word size, Word at, Word bytes) noexcept { return at<=size && bytes<=size-at; }
inline void put32(unsigned char* p, Word n) noexcept {
    for (Word i=0;i!=4;++i) p[i]=static_cast<unsigned char>(n>>(8*i));
}
inline Word get32(const unsigned char* p) noexcept {
    return Word(p[0])|(Word(p[1])<<8)|(Word(p[2])<<16)|(Word(p[3])<<24);
}
inline bool equal(const unsigned char* a,const unsigned char* b,Word n) noexcept {
    for(Word i=0;i<n;++i) if(a[i]!=b[i]) return false;
    return true;
}
inline void branch(unsigned char* out,unsigned char opcode,Word site,Word target) noexcept {
    // x86 EIP arithmetic is modulo 2^32. unsigned subtraction encodes rel32
    // correctly even when the signed displacement crosses the 2 GiB boundary.
    out[0]=opcode; put32(out+1,target-(site+5u));
}
inline bool targets_valid(Word base,Word bytes,const Targets& targets) noexcept {
    if(base!=0x00400000u || !bytes || bytes>UINT32_MAX-base) return false;
    for(Word i=0;i<HookCount;++i)
        if(!range(bytes,Sites[i].rva,Sites[i].bytes) || targets.address[i]<base ||
           targets.address[i]>=base+bytes) return false;
    return true;
}
inline void make_replacement(Word base,const Targets& targets,Word index,unsigned char* out) noexcept {
    for(Word i=0;i<10;++i) out[i]=0x90;
    branch(out,index==0||index==3?0xe8:0xe9,base+Sites[index].rva,targets.address[index]);
}
inline void make_trampolines(Word base,Word trampoline,unsigned char* out) noexcept {
    for(Word i=0;i<TrampolineBytes;++i) out[i]=0xcc;
    for(Word i=0;i<9;++i) out[i]=Sites[2].expected[i];
    branch(out+9,0xe9,trampoline+9,base+Sites[2].rva+9);
    for(Word i=0;i<6;++i) out[CleanupTrampolineOffset+i]=Sites[4].expected[i];
    branch(out+CleanupTrampolineOffset+6,0xe9,trampoline+CleanupTrampolineOffset+6,base+Sites[4].rva+6);
}

// Platform is concrete injected Win32 API in production; fake memory in tests.
// read/write refer only to known mapped bytes, and error() preserves the most
// recent failing API error. writable() returns the previous page protection;
// protect() restores it. configure() must reset itself on partial failure.
// reset() is legal ONLY after every original byte/protection/cache is confirmed.
// Startup quiescence is a PRECONDITION: a multi-site patch is not CPU-atomic.
// Do not call from an arbitrary worker or after the original WinMain has begun.
template<class Platform>
Report install(Platform& p,Word base,Word imageBytes,const Targets& targets) noexcept {
    Report report{NotAttempted,Validate,0,UINT32_MAX,0};
    if(!targets_valid(base,imageBytes,targets)) return report;
    unsigned char actual[10]{};
    for(Word i=0;i<HookCount;++i) {
        if(!p.read(base+Sites[i].rva,actual,Sites[i].bytes) ||
           !equal(actual,Sites[i].expected,Sites[i].bytes)) {
            report.error=p.error();report.failedSite=i;return report;
        }
    }
    report.stage=Allocate;
    const Word trampoline=p.allocate(TrampolineBytes);
    if(!trampoline) {report.error=p.error();return report;}
    report.trampoline=trampoline;
    if(trampoline>UINT32_MAX-TrampolineBytes) {
        report.error=87;
        if(p.free(trampoline)){report.trampoline=0;report.outcome=CleanRollback;}
        else report.outcome=RestartRequired;
        return report;
    }
    report.stage=BuildTrampolines;
    unsigned char trampolineCode[TrampolineBytes]{};
    make_trampolines(base,trampoline,trampolineCode);
    if(!p.write(trampoline,trampolineCode,TrampolineBytes) ||
       !p.executable(trampoline,TrampolineBytes) || !p.flush(trampoline,TrampolineBytes)) {
        report.error=p.error();
        if(p.free(trampoline)){report.trampoline=0;report.outcome=CleanRollback;}
        else report.outcome=RestartRequired;
        return report;
    }
    report.stage=Configure;
    if(!p.configure(trampoline+LoadTrampolineOffset,trampoline+CleanupTrampolineOffset)) {
        report.error=p.error();
        if(p.free(trampoline)){report.trampoline=0;report.outcome=CleanRollback;}
        else report.outcome=RestartRequired;
        return report;
    }
    Word protection[HookCount]{};bool writable[HookCount]{};bool touched[HookCount]{};
    bool failed=false;
    report.stage=MakeWritable;
    for(Word i=0;i<HookCount;++i) {
        if(!p.writable(base+Sites[i].rva,Sites[i].bytes,protection[i])) {
            report.error=p.error();report.failedSite=i;failed=true;break;
        }
        writable[i]=true;
    }
    if(!failed) {
        report.stage=Publish;
        for(Word i=0;i<HookCount;++i) {
            unsigned char replacement[10];make_replacement(base,targets,i,replacement);
            touched[i]=true; // includes partial/ambiguous writes
            if(!p.write(base+Sites[i].rva,replacement,Sites[i].bytes) ||
               !p.read(base+Sites[i].rva,actual,Sites[i].bytes) || !equal(actual,replacement,Sites[i].bytes)) {
                report.error=p.error();report.failedSite=i;failed=true;break;
            }
        }
    }
    if(!failed) {
        report.stage=Flush;
        for(Word i=0;i<HookCount;++i) if(!p.flush(base+Sites[i].rva,Sites[i].bytes)) {
            report.error=p.error();report.failedSite=i;failed=true;break;
        }
    }
    if(!failed) {
        report.stage=RestoreProtection;
        for(Word i=0;i<HookCount;++i) {
            if(!p.protect(base+Sites[i].rva,Sites[i].bytes,protection[i])) {
                report.error=p.error();report.failedSite=i;failed=true;break;
            }
            writable[i]=false;
        }
    }
    if(!failed) {
        report.outcome=Installed;report.stage=Complete;return report;
    }
    // Preserve original failure stage/error, but never declare a rollback merely
    // because writes were attempted. Every original byte, cache and protection
    // must be independently confirmed before callbacks/trampolines are released.
    bool restored=true;
    for(Word i=0;i<HookCount;++i) {
        if(touched[i]) {
            if(!writable[i]) {
                Word ignored=0;
                if(!p.writable(base+Sites[i].rva,Sites[i].bytes,ignored)) {restored=false;continue;}
                writable[i]=true;
            }
            if(!p.write(base+Sites[i].rva,Sites[i].expected,Sites[i].bytes) ||
               !p.read(base+Sites[i].rva,actual,Sites[i].bytes) ||
               !equal(actual,Sites[i].expected,Sites[i].bytes) ||
               !p.flush(base+Sites[i].rva,Sites[i].bytes)) restored=false;
        }
        if(writable[i]) {
            if(!p.protect(base+Sites[i].rva,Sites[i].bytes,protection[i])) restored=false;
            else writable[i]=false;
        }
    }
    if(restored) {
        p.reset();
        if(p.free(trampoline)) {report.trampoline=0;report.outcome=CleanRollback;}
        else report.outcome=RestartRequired;
    } else report.outcome=RestartRequired; // executable allocation/config retained
    return report;
}
} // namespace bf2oe_ai_hook_install
