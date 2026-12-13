#include "ai_hook_transaction.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace bf2oe_ai_hook_install;
struct Fake {
    static constexpr Word Base=0x400000, Bytes=0x600000, Tramp=0x70000000;
    std::vector<unsigned char> image=std::vector<unsigned char>(Bytes,0);
    unsigned char trampoline[TrampolineBytes]{};
    Word protection[HookCount]{};
    std::vector<std::string> calls;
    std::vector<unsigned> failures;
    bool allocated=false,configured=false;
    Fake() {
        for(Word i=0;i<HookCount;++i) {
            std::memcpy(&image[Sites[i].rva],Sites[i].expected,Sites[i].bytes);
            protection[i]=0x20+i;
        }
    }
    bool step(const char* name) {
        calls.push_back(name);
        for(auto n:failures) if(n==calls.size())return false;
        return true;
    }
    Word error() const noexcept{return 1234;}
    unsigned char* memory(Word address) {
        if(address>=Tramp&&address<Tramp+TrampolineBytes)return trampoline+address-Tramp;
        assert(address>=Base&&address<Base+Bytes);return &image[address-Base];
    }
    Word index(Word address) {
        for(Word i=0;i<HookCount;++i)if(address==Base+Sites[i].rva)return i;
        assert(false);return 0;
    }
    bool read(Word address,unsigned char* out,Word n) {
        if(!step("read"))return false;
        std::memcpy(out,memory(address),n);return true;
    }
    bool write(Word address,const unsigned char* source,Word n) {
        bool ok=step(address==Tramp?"write_trampoline":"write_site");
        std::memcpy(memory(address),source,ok?n:n/2);return ok;
    }
    Word allocate(Word n) {assert(n==TrampolineBytes);if(!step("allocate"))return 0;allocated=true;return Tramp;}
    bool free(Word address) {assert(address==Tramp);if(!step("free"))return false;allocated=false;return true;}
    bool executable(Word address,Word n) {assert(address==Tramp&&n==TrampolineBytes);return step("executable");}
    bool writable(Word address,Word,Word& previous) {
        if(!step("writable"))return false;
        Word i=index(address);previous=protection[i];protection[i]=0x40;return true;
    }
    bool protect(Word address,Word,Word previous) {
        if(!step("restore"))return false;
        protection[index(address)]=previous;return true;
    }
    bool flush(Word address,Word) {return step(address==Tramp?"flush_trampoline":"flush_site");}
    bool configure(Word load,Word cleanup) {
        assert(load==Tramp&&cleanup==Tramp+CleanupTrampolineOffset);
        if(!step("configure"))return false;
        configured=true;return true;
    }
    void reset() {calls.push_back("reset");configured=false;}
    bool restored() const {
        for(Word i=0;i<HookCount;++i)
            if(std::memcmp(&image[Sites[i].rva],Sites[i].expected,Sites[i].bytes)||protection[i]!=0x20+i)return false;
        return true;
    }
};
static const Targets targets{{0x950000,0x950100,0x950200,0x950300,0x950400}};
int main() {
    unsigned tests=0;
    {
        unsigned char branchBytes[5];
        branch(branchBytes,0xe9,0x10000000,0xf0000000);
        assert(0x10000005u+get32(branchBytes+1)==0xf0000000);++tests;
        branch(branchBytes,0xe8,0xf0000000,0x10000000);
        assert(0xf0000005u+get32(branchBytes+1)==0x10000000);++tests;
    }
    std::vector<std::string> baseline;
    {
        Fake p;Report r=install(p,Fake::Base,Fake::Bytes,targets);
        assert(r.outcome==Installed&&r.stage==Complete&&p.allocated&&p.configured);
        assert(get32(p.trampoline+10)+Fake::Tramp+14==Fake::Base+Sites[2].rva+9);
        assert(get32(p.trampoline+CleanupTrampolineOffset+7)+Fake::Tramp+CleanupTrampolineOffset+11==Fake::Base+Sites[4].rva+6);
        assert(!std::memcmp(p.trampoline,Sites[2].expected,9));
        assert(!std::memcmp(p.trampoline+CleanupTrampolineOffset,Sites[4].expected,6));
        for(Word i=0;i<HookCount;++i) {
            unsigned char wanted[10];make_replacement(Fake::Base,targets,i,wanted);
            assert(!std::memcmp(&p.image[Sites[i].rva],wanted,Sites[i].bytes));
            assert(p.protection[i]==0x20+i);
        }
        baseline=p.calls;++tests;
    }
    // Every actual normal-path operation fails once, not a handpicked happy
    // path. Partial site writes are included and must restore exact originals.
    for(unsigned i=1;i<=baseline.size();++i) {
        Fake p;p.failures.push_back(i);Report r=install(p,Fake::Base,Fake::Bytes,targets);
        assert(r.outcome!=Installed&&r.outcome!=RestartRequired);
        assert(p.restored()&&!p.allocated&&!p.configured);++tests;
    }
    // Verify each rollback operation has its failure surfaced and never frees
    // memory while any site may still target it. Trigger first publication fail.
    unsigned trigger=0;
    for(unsigned i=0;i<baseline.size();++i)if(baseline[i]=="write_site"){trigger=i+1;break;}
    Fake clean;clean.failures={trigger};Report rolled=install(clean,Fake::Base,Fake::Bytes,targets);
    assert(rolled.outcome==CleanRollback);
    for(unsigned i=trigger+1;i<=clean.calls.size();++i) {
        if(clean.calls[i-1]=="reset")continue;
        Fake p;p.failures={trigger,i};Report r=install(p,Fake::Base,Fake::Bytes,targets);
        assert(r.outcome==RestartRequired);assert(p.allocated);
        if(clean.calls[i-1]!="free")assert(p.configured);
        ++tests;
    }
    {
        Fake p;p.image[Sites[2].rva]^=1;Report r=install(p,Fake::Base,Fake::Bytes,targets);
        assert(r.outcome==NotAttempted&&!p.allocated&&!p.configured);++tests;
    }
    {
        Fake p;Targets bad=targets;bad.address[3]=0x1111;
        assert(install(p,Fake::Base,Fake::Bytes,bad).outcome==NotAttempted&&p.calls.empty());++tests;
    }
    std::printf("PASS %u focused hook transaction cases (5 seams, rollback fault injection, x86 rel32)\n",tests);
}
