// Isolated P0; not a game hook and not a generic shader VM.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>
#include <functional>

namespace hudp0 {
using Word = uint32_t;
using Vec4 = std::array<float, 4>;
using Matrix = std::array<Vec4, 4>; // Four OUTPUT rows, acting on (input.x,y,z,1).
struct Error : std::runtime_error {
    size_t offset;
    Error(const std::string& text, size_t at = 0) : std::runtime_error(text), offset(at) {}
};
struct Caps { unsigned constants = 256, temps = 32, slots = 512; };
struct Contract {
    // All must be independently established by the caller, never inferred from size/name/hash.
    bool confirmedHudDraw = false;
    bool unchangedFloat3Position = false; // Exact original bytes; w supplied by declaration = 1.
    bool unshiftedCenterRole = false;     // No native anchor shift / full-screen stretch / animation.
    bool finalCommitCompleted = false;
    bool pureDevice = false;
    Matrix target{}; // Actual authoritative W*V*P transformed to output rows, not guessed ortho.
    double coefficientTolerance = 1e-6; // Affine real-arithmetic check, NOT bit-exact GPU proof.
};
struct Instruction { size_t at; unsigned opcode, args, slots; size_t alternative=0, end=0; };
struct Program {
    Word version=0xfffe0300u;
    Caps limits{};
    std::vector<Instruction> instructions;
    std::array<bool, 256> constants{};
    std::array<bool, 32> temps{};
    std::array<bool,16> booleans{};
    std::array<unsigned, 16> inputs{};
    std::array<unsigned, 12> outputs{};
    int positionInput = -1, positionOutput = -1;
    unsigned positionOutputType=6;
    unsigned slots = 0;
    size_t end = 0;
};
inline unsigned type(Word w) { return ((w >> 28) & 7) | ((w >> 8) & 24); }
inline unsigned number(Word w) { return w & 0x7ff; }
inline Word reg(unsigned t, unsigned n) { return 0x80000000u | ((t & 7) << 28) | ((t & 24) << 8) | n; }
inline Word dst(unsigned t, unsigned n, unsigned mask = 15) { return reg(t,n) | (mask << 16); }
inline Word src(unsigned t, unsigned n, unsigned swizzle = 0xe4) { return reg(t,n) | (swizzle << 16); }
inline Word op(unsigned code, unsigned args) { return code | (args << 24); }
inline bool legacy(const Program& p) { return p.version==0xfffe0101u; }
inline Word instruction(const Program& p,unsigned code,unsigned args) {return legacy(p)?code:op(code,args);}
inline unsigned outputIndex(const Program& p,Word d) {
    if(!legacy(p))return number(d);
    const unsigned t=type(d),n=number(d);
    return t==4?0:t==5?1+n:3+n; // oPos, oD0..1, oT0..7 occupy distinct proof registers.
}
inline bool positionDestination(const Program& p,Word d) {
    return type(d)==p.positionOutputType&&number(d)==static_cast<unsigned>(p.positionOutput);
}
inline Caps profileCaps(Word version,Caps caps) {
    if(version==0xfffe0101u) {
        caps.temps=(std::min)(caps.temps,12u);caps.constants=(std::min)(caps.constants,96u);caps.slots=(std::min)(caps.slots,128u);
    }
    return caps;
}
inline bool matrixOp(unsigned o) { return o >= 20 && o <= 24; }
inline unsigned matrixRows(unsigned o) { return o == 20 || o == 22 ? 4 : o == 24 ? 2 : 3; }
inline unsigned matrixColumns(unsigned o) { return o <= 21 ? 4 : 3; }
inline std::pair<unsigned,unsigned> format(unsigned code, size_t at) {
    switch (code) {
    case 0: return {0,1}; // nop
    case 1: case 6: case 7: case 14: case 15: case 19: case 35: return {2,1};
    case 2: case 3: case 5: case 8: case 9: case 10: case 11: case 12: case 13: return {3,1};
    case 4: return {4,1};
    case 18: return {4,2}; // lrp
    case 20: case 21: case 22: case 23: case 24: return {3,matrixRows(code)};
    case 40: return {1,3}; // if b#; uniform snapshot required
    case 41: return {2,3}; // if_comp; opaque non-POSITION branch only
    case 42: case 43: return {0,1}; // else / endif
    case 31: return {2,0}; // dcl
    case 81: return {5,0}; // def
    default: throw Error("unsupported_opcode_or_control_flow_" + std::to_string(code), at);
    }
}
inline void operand(Word w, bool destination, Program& p, const Caps& caps, size_t at) {
    if (!(w & 0x80000000u) || (w & 0x0000c000u)) throw Error("bad_parameter_bits",at);
    if (w & 0x00002000u) throw Error("relative_addressing",at);
    unsigned t=type(w), n=number(w);
    if (destination) {
        if ((w & 0x0f000000u) || ((w >> 20)&15)>1 || !((w>>16)&15)) throw Error("bad_destination_modifier_or_mask",at);
        if(legacy(p)) {
            if(w&0x0ff00000u)throw Error("vs11_destination_modifier",at);
            if(t!=0&&t!=1&&t!=2&&t!=4&&t!=5&&t!=6)throw Error("unsupported_destination_register",at);
        } else if (t != 0 && t != 6 && t != 1 && t != 2) throw Error("unsupported_destination_register",at);
    } else {
        unsigned mod=(w>>24)&15;
        if (mod != 0 && mod != 1 && mod != 11 && mod != 12) throw Error("unsupported_source_modifier",at);
        if(legacy(p)&&mod>1)throw Error("vs11_source_modifier",at);
        if (t != 0 && t != 1 && t != 2) throw Error("output_read_or_unsupported_source_register",at);
    }
    if (t==0) { if(n>=caps.temps || n>=32) throw Error("temp_range",at); p.temps[n]=true; }
    if (t==1 && n>=16) throw Error("input_range",at);
    if (t==2) { if(n>=caps.constants || n>=256) throw Error("constant_range",at); p.constants[n]=true; }
    if(legacy(p)) {
        if((t==4&&n!=0)||(t==5&&n>=2)||(t==6&&n>=8))throw Error("vs11_output_range",at);
    } else if (t==6 && n>=12) throw Error("output_range",at);
}
inline Program inspect(const std::vector<Word>& words, const Caps& caps = {}) {
    if (caps.constants>256 || !caps.constants || caps.temps>32 || !caps.temps || caps.slots>32768 || !caps.slots) throw Error("unsupported_caps");
    if (words.empty() || (words[0]!=0xfffe0300u&&words[0]!=0xfffe0101u)) throw Error("only_vs_1_1_or_3_0_supported");
    if(words.size()>65536) throw Error("token_budget");
    Program p;p.version=words[0];p.limits=profileCaps(p.version,caps);
    const Caps& limits=p.limits;bool body=false; bool ended=false;
    // D3D9 VS1.1 outputs are implicit. Its FXC input DCL tokens have no
    // instruction-length field, and must agree with the independently checked
    // standard declaration's first FLOAT3 POSITION0 element at v0.
    if(legacy(p)){p.positionOutput=0;p.positionOutputType=4;}
    std::vector<size_t> branches;
    std::array<bool,256> definitions{};
    std::array<bool,16*14> inputSemantics{};
    std::array<bool,16*14> outputSemantics{};
    for(size_t i=1;i<words.size();) {
        Word w=words[i]; unsigned code=w&0xffff;
        if(code==0xffff) {
            if(w!=0x0000ffffu || i+1!=words.size()) throw Error("bad_end_or_trailing_tokens",i);
            p.end=i; ended=true; break;
        }
        if(code==0xfffe) {
            if(w&0x80000000u) throw Error("bad_comment",i);
            size_t n=(w>>16)&0x7fff;
            if(n>words.size()-i-1) throw Error("truncated_comment",i);
            i+=1+n; continue;
        }
        if(w&0xf0000000u) throw Error("predication_or_reserved_instruction_bits",i);
        unsigned control=(w>>16)&255;
        if((code!=41 && control) || (code==41 && (control<1 || control>6)))throw Error("unsupported_instruction_controls",i);
        if(legacy(p)&&!(code<=5||code==8||code==9||(code>=10&&code<=13)||matrixOp(code)||code==31||code==81))
            throw Error("vs11_unsupported_opcode_"+std::to_string(code),i);
        auto f=format(code,i); unsigned n=legacy(p)?f.first:(w>>24)&15;
        if((legacy(p)?w!=code:n!=f.first) || n>words.size()-i-1) throw Error("bad_instruction_length",i);
        if(code==31) {
            if(body) throw Error("late_declaration",i);
            Word sem=words[i+1], d=words[i+2];
            if((sem&~0x800f000fu) || !(sem&0x80000000u) || (sem&15)>13) throw Error("bad_declaration_semantic",i);
            operand(d,true,p,limits,i+2);
            if(d&0x00f00000u) throw Error("declaration_modifier",i);
            unsigned t=type(d), r=number(d), usage=sem&15, index=(sem>>16)&15, mask=(d>>16)&15;
            if(legacy(p)&&(t!=1||(usage==0&&r!=0)||(r==0&&(usage!=0||index!=0))))throw Error("vs11_declaration_mapping",i);
            if(t!=1 && t!=6) throw Error("unsupported_declaration_type",i);
            if(usage==9) throw Error("positiont_not_supported",i);
            auto& seen=t==1?inputSemantics:outputSemantics;
            if(seen[index*14+usage]) throw Error("duplicate_semantic",i);
            seen[index*14+usage]=true;
            if(t==1) { if(p.inputs[r]) throw Error("packed_or_duplicate_input_declaration",i); p.inputs[r]=mask; }
            else { if(p.outputs[r]) throw Error("packed_or_duplicate_output_declaration",i); p.outputs[r]=mask; }
            if(usage==0) {
                if(index || mask!=15) throw Error("position_requires_index0_xyzw",i);
                int& pos=t==1?p.positionInput:p.positionOutput;
                if(pos!=-1) throw Error("duplicate_position",i);
                pos=static_cast<int>(r);
            }
        } else if(code==81) {
            if(body) throw Error("late_def",i);
            Word d=words[i+1]; operand(d,true,p,limits,i+1);
            if(type(d)!=2 || ((d>>16)&255)!=15 || definitions[number(d)]) throw Error("bad_or_duplicate_def",i);
            definitions[number(d)]=true;
        } else if(code>=40 && code<=43) {
            body=true;
            if(code==40 || code==41) {
                if(branches.size()>=24)throw Error("conditional_nesting_limit",i);
                branches.push_back(p.instructions.size());
                if(code==40) {
                    Word b=words[i+1]; unsigned modifier=(b>>24)&15;
                    if(!(b&0x80000000u) || (b&0x0000e000u) || type(b)!=14 || number(b)>=16 || (modifier!=0 && modifier!=13))
                        throw Error("only_static_bool_if_supported",i);
                    p.booleans[number(b)]=true;
                } else {
                    for(unsigned j=1;j<=2;++j) {
                        operand(words[i+j],false,p,limits,i+j);
                        if(type(words[i+j])==1 && !p.inputs[number(words[i+j])])throw Error("undeclared_input",i+j);
                    }
                }
            } else if(code==42) {
                if(branches.empty() || p.instructions[branches.back()].alternative)throw Error("unmatched_or_duplicate_else",i);
                p.instructions[branches.back()].alternative=p.instructions.size();
            } else {
                if(branches.empty())throw Error("unmatched_endif",i);
                p.instructions[branches.back()].end=p.instructions.size();branches.pop_back();
            }
        } else if(code!=0) {
            body=true; Word d=words[i+1]; operand(d,true,p,limits,i+1);
            if(type(d)!=0 && !(legacy(p)?type(d)>=4&&type(d)<=6:type(d)==6)) throw Error("arithmetic_destination_not_temp_or_output",i);
            if(legacy(p)&&type(d)!=0)p.outputs[outputIndex(p,d)]|=(d>>16)&15;
            if(!legacy(p)&&type(d)==6 && (!p.outputs[number(d)] || (((d>>16)&15)&~p.outputs[number(d)]))) throw Error("undeclared_output_or_component",i);
            for(unsigned j=2;j<=n;++j) {
                operand(words[i+j],false,p,limits,i+j);
                if(type(words[i+j])==1 && !p.inputs[number(words[i+j])]) throw Error("undeclared_input",i+j);
            }
            if(legacy(p)) {
                int constant=-1,input=-1;
                for(unsigned j=2;j<=n;++j) {
                    const Word s=words[i+j];const unsigned t=type(s);
                    if(t!=1&&t!=2)continue;
                    int& seen=t==1?input:constant;const int r=static_cast<int>(number(s));
                    if(seen>=0&&seen!=r)throw Error("vs11_read_port_limit",i+j);
                    seen=r;
                }
            }
            if(matrixOp(code)) {
                Word m=words[i+3]; unsigned rows=matrixRows(code);
                if(type(m)!=2 || ((m>>16)&0xfff)!=0xe4 || ((d>>16)&15)!=(1u<<rows)-1) throw Error("unsupported_matrix_form",i);
                for(unsigned r=0;r<rows;++r) operand(src(2,number(m)+r),false,p,limits,i+3);
            }
        }
        p.slots+=f.second;
        if(p.slots>limits.slots) throw Error("original_instruction_cap",i);
        p.instructions.push_back({i,code,n,f.second}); i+=n+1;
    }
    if(!ended) throw Error("missing_end");
    if(!branches.empty())throw Error("unclosed_conditional");
    if(p.positionInput<0 || p.positionOutput<0) throw Error("missing_position_dcl");
    if(legacy(p)&&(!p.inputs[0]||p.outputs[0]!=15))throw Error("vs11_position_not_complete");
    return p;
}
// Small affine proof domain, not an execution engine: nonlinear values become opaque.
// Four coefficients represent x,y,z,constant for the FLOAT3 POSITION input.
struct Value {
    bool defined=false, affine=false;
    std::array<double,4> a{};
    static Value unknown() { Value v; v.defined=true; return v; }
    static Value constant(double x) { Value v; v.defined=v.affine=true; v.a[3]=x; return v; }
    bool isConstant() const { return affine && a[0]==0 && a[1]==0 && a[2]==0; }
};
inline Value scale(Value a,double n) { if(!a.defined) throw Error("uninitialized_temp_read"); if(a.affine) for(auto& x:a.a)x*=n; return a; }
inline Value add(Value a,Value b) {
    if(!a.defined || !b.defined) throw Error("uninitialized_temp_read");
    if(!a.affine || !b.affine) return Value::unknown();
    for(unsigned j=0;j<4;++j)a.a[j]+=b.a[j];
    return a;
}
inline Value mul(Value a,Value b) {
    if(!a.defined || !b.defined) throw Error("uninitialized_temp_read");
    if(!a.affine || !b.affine) return Value::unknown();
    if(a.isConstant()) return scale(b,a.a[3]);
    if(b.isConstant()) return scale(a,b.a[3]);
    return Value::unknown();
}
inline Value absolute(Value a) {
    if(!a.defined) throw Error("uninitialized_temp_read");
    return a.isConstant()?Value::constant(std::fabs(a.a[3])):Value::unknown();
}
struct Result {
    Program program;
    std::vector<Word> words;
    int scratchTemp=-1, constantSlot=-1;
    unsigned addedSlots=0;
    bool alreadyCanonical=false;
    std::array<std::array<double,4>,4> originalPosition{};
};
inline Result rewrite(const std::vector<Word>& words, const std::vector<Vec4>& liveConstants,
                      const Contract& contract, const Caps& caps = {},
                      const std::array<int,16>* liveBooleans = nullptr) {
    if(!contract.confirmedHudDraw || !contract.unchangedFloat3Position || !contract.unshiftedCenterRole || !contract.finalCommitCompleted || contract.pureDevice)
        throw Error("draw_contract_not_established");
    if(contract.coefficientTolerance<0 || contract.coefficientTolerance>1e-5 || !std::isfinite(contract.coefficientTolerance)) throw Error("invalid_tolerance");
    for(const auto& row:contract.target)for(float x:row)if(!std::isfinite(x))throw Error("nonfinite_target");
    if(contract.target[3]!=Vec4{0,0,0,1})throw Error("target_w_not_one");
    Result result; result.program=inspect(words,caps); auto& p=result.program;
    if(liveConstants.size()<p.limits.constants)throw Error("incomplete_constant_snapshot");
    std::array<std::array<Value,4>,32> temps{};
    std::array<std::array<Value,4>,12> outputs{};
    std::array<Vec4,256> constants{};
    for(unsigned i=0;i<p.limits.constants;++i)constants[i]=liveConstants[i];
    for(const auto& ins:p.instructions) if(ins.opcode==81) {
        unsigned n=number(words[ins.at+1]);
        for(unsigned j=0;j<4;++j)std::memcpy(&constants[n][j],&words[ins.at+2+j],4);
    }
    auto read=[&](Word s,unsigned lane)->Value {
        unsigned t=type(s), n=number(s), c=(s>>(16+lane*2))&3;
        Value v;
        if(t==0)v=temps[n][c];
        else if(t==1) {
            if(n==static_cast<unsigned>(p.positionInput)) {
                v=Value::constant(c==3?1:0); if(c<3)v.a[c]=1;
            } else v=Value::unknown();
        } else {
            if(!std::isfinite(constants[n][c]))throw Error("nonfinite_constant");
            v=Value::constant(constants[n][c]);
        }
        if(!v.defined)throw Error("uninitialized_temp_read");
        unsigned modifier=(s>>24)&15;
        if(modifier==11 || modifier==12)v=absolute(v);
        if(modifier==1 || modifier==12)v=scale(v,-1);
        return v;
    };
    std::function<void(size_t,size_t)> evaluate;
    evaluate=[&](size_t begin,size_t end) {
      for(size_t ix=begin;ix<end;++ix) {
        const auto& ins=p.instructions[ix];
        unsigned code=ins.opcode; size_t at=ins.at;
        if(code==0 || code==31 || code==81)continue;
        if(code==40) {
            if(!liveBooleans)throw Error("boolean_snapshot_required",at);
            Word b=words[at+1];bool chosen=(*liveBooleans)[number(b)]!=0;
            if(((b>>24)&15)==13)chosen=!chosen;
            if(chosen)evaluate(ix+1,ins.alternative?ins.alternative:ins.end);
            else if(ins.alternative)evaluate(ins.alternative+1,ins.end);
            ix=ins.end;continue;
        }
        if(code==41) {
            // Preserve the original varying-color control flow verbatim. We do not
            // execute its condition/body. A conservative write barrier blocks any
            // later POSITION dependency on it. Position writes within it reject.
            for(size_t j=ix+1;j<ins.end;++j) {
                const auto& inner=p.instructions[j];
                if(inner.opcode==0 || (inner.opcode>=40 && inner.opcode<=43))continue;
                Word d=words[inner.at+1];
                if(positionDestination(p,d))throw Error("position_written_in_varying_control_flow",inner.at);
                auto& out=type(d)==0?temps[number(d)]:outputs[outputIndex(p,d)];
                for(unsigned lane=0;lane<4;++lane)if(d&(1u<<(16+lane)))out[lane]=Value::unknown();
            }
            ix=ins.end;continue;
        }
        if(code==42 || code==43)throw Error("unexpected_conditional_boundary",at);
        Word d=words[at+1], s=words[at+2]; unsigned mask=(d>>16)&15;
        std::array<Value,4> computed{}; // Simultaneous reads before writes, including r0 = r0... .
        try {
            for(unsigned lane=0;lane<4;++lane)if(mask&(1u<<lane)) {
                Value a, b, v;
                if(code!=8 && code!=9 && !matrixOp(code)) {
                    unsigned sourceLane=(code==6 || code==7 || code==14 || code==15)?0:lane;
                    a=read(s,sourceLane);
                    b=ins.args>=3?read(words[at+3],lane):Value::constant(0);
                }
                if(code==1)v=a;
                else if(code==2)v=add(a,b);
                else if(code==3)v=add(a,scale(b,-1));
                else if(code==4)v=add(mul(a,b),read(words[at+4],lane));
                else if(code==5)v=mul(a,b);
                else if(code==8 || code==9 || matrixOp(code)) {
                    v=Value::constant(0); unsigned count=code==8?3:code==9?4:matrixColumns(code);
                    Word rhs=matrixOp(code)?src(2,number(words[at+3])+lane):words[at+3];
                    for(unsigned j=0;j<count;++j)v=add(v,mul(read(s,j),read(rhs,j)));
                } else if(code==18) v=add(mul(a,add(b,scale(read(words[at+4],lane),-1))),read(words[at+4],lane));
                else if(code==35)v=absolute(a);
                else if(code>=10 && code<=13 && a.isConstant() && b.isConstant()) {
                    double x=a.a[3],y=b.a[3];
                    v=Value::constant(code==10?(x<y?x:y):code==11?(x>y?x:y):code==12?(x<y?1:0):(x>=y?1:0));
                } else {
                    // Other whitelisted straight-line arithmetic is preserved but never
                    // interpreted to approve geometry (reciprocal/rsq/exp/log/frc/compare).
                    v=Value::unknown();
                }
                if(d&0x00100000u) {
                    if(v.isConstant())v=Value::constant(v.a[3]<0?0:v.a[3]>1?1:v.a[3]); else v=Value::unknown();
                }
                computed[lane]=v;
            }
        } catch(const Error& e) { throw Error(e.what(),at); }
        auto& out=type(d)==0?temps[number(d)]:outputs[outputIndex(p,d)];
        for(unsigned lane=0;lane<4;++lane)if(mask&(1u<<lane))out[lane]=computed[lane];
      }
    };
    evaluate(0,p.instructions.size());
    bool equal=true;
    for(unsigned lane=0;lane<4;++lane) {
        const auto& v=outputs[p.positionOutput][lane];
        if(!v.defined || !v.affine)throw Error("position_not_proven_affine");
        for(unsigned j=0;j<4;++j) {
            if(!std::isfinite(v.a[j]))throw Error("nonfinite_affine_result");
            result.originalPosition[lane][j]=v.a[j];
            double error=std::fabs(v.a[j]-contract.target[lane][j]);
            if(error>contract.coefficientTolerance) { equal=false; if(lane!=0)throw Error("canonical_yzw_not_proven"); }
        }
    }
    result.words=words;
    if(equal) { result.alreadyCanonical=true; return result; }
    for(unsigned i=0;i<p.limits.temps;++i)if(!p.temps[i]) {result.scratchTemp=static_cast<int>(i);break;}
    for(unsigned i=0;i<p.limits.constants;++i)if(!p.constants[i]) {result.constantSlot=static_cast<int>(i);break;}
    if(result.scratchTemp<0)throw Error("no_unused_temp");
    if(result.constantSlot<0)throw Error("no_unused_constant");
    if(p.slots+2>p.limits.slots)throw Error("rewritten_instruction_cap");
    if(words.size()+7>65536)throw Error("rewritten_token_budget");
    for(const auto& ins:p.instructions)if(ins.opcode!=31 && ins.opcode!=81 && ins.opcode!=0 && !(ins.opcode>=40 && ins.opcode<=43)) {
        Word& d=result.words[ins.at+1];
        if(positionDestination(p,d))
            d=(d&~0x70001800u&~0x7ffu)|reg(0,result.scratchTemp);
    }
    result.words.pop_back();
    // Output registers are write-only. Read our proven-unused scratch, NEVER o#.
    result.words.insert(result.words.end(),{instruction(p,1,2),dst(p.positionOutputType,p.positionOutput,14),src(0,result.scratchTemp),
        instruction(p,9,3),dst(p.positionOutputType,p.positionOutput,1),src(1,p.positionInput),src(2,result.constantSlot),0x0000ffffu});
    result.addedSlots=2;
    inspect(result.words,caps); // Token/resource revalidation; device validation is still mandatory.
    return result;
}
} // namespace hudp0
