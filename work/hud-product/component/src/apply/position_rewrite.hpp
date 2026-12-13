#pragma once
#include "../p0b/position_authority.hpp"
#include "x_mapping_proof.hpp"
namespace hudapply {
enum class PositionRewriteMode { CanonicalAll, PreserveYzw, WeaponGuiPreserveYzw };
struct Rewrite {hudp0::Program program;std::vector<hudp0::Word> words;unsigned scratchTemp=0,constantBase=0;};
// Structural mechanism only. Admission is a separate, per-draw policy, never a
// resource whitelist or a fabricated NativeTickContract. Derived from tested P0B.
inline Rewrite rewritePosition(const std::vector<hudp0::Word>& words,const hudp0::Caps& caps,
                               PositionRewriteMode mode=PositionRewriteMode::CanonicalAll) {
    using namespace hudp0;
    Rewrite r;r.program=inspect(words,caps);auto& p=r.program;
    // Only a complete native weapon-role/full-canvas admission owns arbitrary
    // source X. Ordinary GUI and the existing legacy routes retain their proof.
    if(mode!=PositionRewriteMode::WeaponGuiPreserveYzw&&
       (legacy(p)||mode==PositionRewriteMode::PreserveYzw)&&!proportionalXMapping(words,p))throw Error("x_mapping_not_proven");
    // A private derived-program marker is a double-patch guard, NOT admission by resource hash/name.
    const Word marker=0x41473048u; // H0GA generic structural transform, not admission
    for(size_t i=1;i<words.size();) {
        unsigned code=words[i]&0xffff;
        if(code==0xfffe) {
            unsigned n=(words[i]>>16)&0x7fff;
            if(n==2 && (words[i+1]==marker || words[i+1]==0x42503048u || words[i+1]==0x43463048u) && words[i+2]==1)throw Error("owned_tick_clone_already_present");
            i+=1+n;
        } else if(code==0xffff)break;
        else i+=1+(legacy(p)?format(code,i).first:(words[i]>>24)&15);
    }
    int temp=-1,block=-1;
    for(unsigned i=0;i<p.limits.temps;++i)if(!p.temps[i]) {temp=static_cast<int>(i);break;}
    for(unsigned i=0;i+4<=p.limits.constants;++i)if(!p.constants[i]&&!p.constants[i+1]&&!p.constants[i+2]&&!p.constants[i+3]) {block=static_cast<int>(i);break;}
    if(temp<0)throw Error("no_unused_temp");
    if(block<0)throw Error("no_unused_four_constant_block");
    const bool preserve=mode==PositionRewriteMode::PreserveYzw||mode==PositionRewriteMode::WeaponGuiPreserveYzw;
    if(p.slots+(preserve?2:4)>p.limits.slots)throw Error("rewritten_instruction_cap");
    if(words.size()+(preserve?10:19)>65536)throw Error("rewritten_token_budget");
    r.scratchTemp=static_cast<unsigned>(temp);r.constantBase=static_cast<unsigned>(block);r.words=words;
    for(const auto& ins:p.instructions) {
        if(ins.opcode==0 || ins.opcode==31 || ins.opcode==81 || (ins.opcode>=40&&ins.opcode<=43))continue;
        Word& d=r.words[ins.at+1];
        if(positionDestination(p,d))d=(d&~0x70001800u&~0x7ffu)|reg(0,r.scratchTemp);
    }
    r.words.pop_back();
    r.words.insert(r.words.end(),{0x0002fffeu,marker,1});
    if(preserve)r.words.insert(r.words.end(),{instruction(p,1,2),dst(p.positionOutputType,p.positionOutput,14),src(0,r.scratchTemp)});
    for(unsigned lane=0;lane<(preserve?1u:4u);++lane)r.words.insert(r.words.end(),{instruction(p,9,3),dst(p.positionOutputType,p.positionOutput,1u<<lane),src(1,p.positionInput),src(2,r.constantBase+lane)});
    r.words.push_back(0x0000ffffu);inspect(r.words,caps);
    return r;
}
}
