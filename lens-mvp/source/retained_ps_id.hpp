#pragma once
#include "coverage.hpp"
#include "shader_depth_policy.hpp"
#include <array>
#include <new>

// Observation-only PS2/3 transform. Keep oDepth and texkill. PS3 overwrites
// COLOR0 at the sole final END. PS2 uses the existing full-mask MOV oC0.
// For cutout geometry, preserve alpha. PS2 can update RGB before that MOV
// when the final output reads an unmodified temporary.
namespace bf2oe_ps_id {
using coverage::Ref;
struct Plan {
    std::vector<DWORD> code;
    UINT constant=0,slots=0;
    bool eligible=false;
    const char* stage="retained_ps_unproved";
};
inline Plan rewrite(const DWORD* words,size_t count,UINT maxSlots,bool preserveAlpha=false){
    Plan p;auto reject=[&](const char* reason){p.stage=reason;return p;};
    if(!words||count<2||count>262144||!maxSlots)return reject("retained_ps_input");
    const bool sm3=words[0]==D3DPS_VERSION(3,0);
    if(!sm3&&!bf2oe_shader_depth::ps2_profile(words[0]))return reject("retained_ps_model");
    const UINT constants=sm3?224u:32u;
    std::array<bool,224> used{};bool executable=false,color=false;DWORD colorMask=0;UINT arithmetic=0,texture=0;size_t colorAt=0;
    for(size_t at=1;at<count;){
        const DWORD instruction=words[at],op=instruction&D3DSI_OPCODE_MASK;
        if(op==D3DSIO_END){
            if(instruction!=D3DSIO_END||at+1!=count||!color)return reject("retained_ps_end_or_color");
            if(preserveAlpha&&!(colorMask&D3DSP_WRITEMASK_3))return reject("retained_ps_alpha_unwritten");
            DWORD finalTemp=0;
            if(preserveAlpha&&!sm3){
                const DWORD source=words[colorAt+2];
                finalTemp=source&D3DSP_REGNUM_MASK;
                if(colorAt+3!=at||source!=(0x80e40000u|finalTemp))
                    return reject("retained_ps_sm2_alpha_shape");
            }
            const UINT added=(sm3||preserveAlpha)?1u:0u;
            if(p.slots+added>maxSlots||(!sm3&&maxSlots<=96&&arithmetic+added>64))return reject("retained_ps_slot_limit");
            UINT free=constants;while(free&&used[free-1])--free;
            if(!free)return reject("retained_ps_no_free_constant");
            p.constant=free-1;p.code.assign(words,words+at);
            if(sm3){
                p.code.push_back((2u<<D3DSI_INSTLENGTH_SHIFT)|D3DSIO_MOV);
                p.code.push_back(preserveAlpha?0x80070800u:0x800f0800u); // oC0, RGB or RGBA
                p.code.push_back(0xa0e40000u|p.constant); // cN, identity swizzle
            }else if(preserveAlpha){
                // The existing MOV still writes the original alpha once.
                const DWORD rgb[]{(2u<<D3DSI_INSTLENGTH_SHIFT)|D3DSIO_MOV,
                    0x80070000u|finalTemp,0xa0e40000u|p.constant};
                p.code.insert(p.code.begin()+colorAt,rgb,rgb+3);
            }else{
                p.code[colorAt+1]=0x800f0800u;p.code[colorAt+2]=0xa0e40000u|p.constant;
            }
            p.code.push_back(D3DSIO_END);p.slots+=added;p.eligible=true;p.stage="retained_ps_ready";return p;
        }
        if(op==D3DSIO_COMMENT){
            const UINT n=(instruction&D3DSI_COMMENTSIZE_MASK)>>D3DSI_COMMENTSIZE_SHIFT;
            if((instruction&0x80000000u)||n>count-at-1)return reject("retained_ps_comment");
            at+=size_t(n)+1;continue;
        }
        enum Kind{Ordinary,Declare,Define,DefineI,DefineB,Kill,Sample};Kind kind=Ordinary;
        UINT n=0,cost=1,matrix=0;
        switch(op){
        case D3DSIO_NOP:n=0;break;
        case D3DSIO_MOV:case D3DSIO_RCP:case D3DSIO_RSQ:case D3DSIO_EXP:case D3DSIO_LOG:
        case D3DSIO_FRC:case D3DSIO_ABS:n=2;break;
        case D3DSIO_NRM:n=2;cost=3;break;
        case D3DSIO_DSX:case D3DSIO_DSY:if(!sm3)return reject("retained_ps_opcode_model");n=2;cost=2;break;
        case D3DSIO_ADD:case D3DSIO_SUB:case D3DSIO_MUL:case D3DSIO_DP3:case D3DSIO_DP4:
        case D3DSIO_MIN:case D3DSIO_MAX:n=3;break;
        case D3DSIO_POW:n=3;cost=3;break;
        case D3DSIO_CRS:n=3;cost=2;break;
        case D3DSIO_M3x2:n=3;cost=matrix=2;break;
        case D3DSIO_M3x3:case D3DSIO_M4x3:n=3;cost=matrix=3;break;
        case D3DSIO_M3x4:case D3DSIO_M4x4:n=3;cost=matrix=4;break;
        case D3DSIO_MAD:case D3DSIO_CMP:n=4;break;
        case D3DSIO_LRP:case D3DSIO_DP2ADD:n=4;cost=2;break;
        case D3DSIO_SINCOS:n=sm3?2u:4u;cost=8;break;
        case D3DSIO_TEX:kind=Sample;n=3;cost=sm3?6u:1u;break; // worst-case cube/bias form
        case D3DSIO_TEXLDD:if(!sm3)return reject("retained_ps_opcode_model");kind=Sample;n=5;cost=3;break;
        case D3DSIO_TEXLDL:if(!sm3)return reject("retained_ps_opcode_model");kind=Sample;n=3;cost=5;break;
        case D3DSIO_TEXKILL:kind=Kill;n=1;cost=sm3?2u:1u;break;
        case D3DSIO_DCL:kind=Declare;n=2;cost=0;break;
        case D3DSIO_DEF:kind=Define;n=5;cost=0;break;
        case D3DSIO_DEFI:if(!sm3)return reject("retained_ps_opcode_model");kind=DefineI;n=5;cost=0;break;
        case D3DSIO_DEFB:if(!sm3)return reject("retained_ps_opcode_model");kind=DefineB;n=2;cost=0;break;
        // All flow control/RET/predication and unknown opcodes reject.
        default:return reject("retained_ps_flow_or_unknown_opcode");
        }
        const DWORD controls=instruction&0x00ff0000u;
        if((instruction&0xf0000000u)||
           ((instruction&D3DSI_INSTLENGTH_MASK)>>D3DSI_INSTLENGTH_SHIFT)!=n||n>count-at-1||
           (controls&&(op!=D3DSIO_TEX||(controls!=D3DSI_TEXLD_PROJECT&&controls!=D3DSI_TEXLD_BIAS))))return reject("retained_ps_instruction_shape");
        if((kind==Declare||kind==Define||kind==DefineI||kind==DefineB)&&executable)return reject("retained_ps_late_declaration");
        for(UINT offset=1;offset<=n;++offset){
            if((kind==Define||kind==DefineI||kind==DefineB)&&offset>1)break;
            if(kind==Declare&&offset==1)continue; // usage/sampler token, not a register
            const DWORD operand=words[at+offset],type=bf2oe_shader_depth::register_type(operand),number=operand&D3DSP_REGNUM_MASK;
            if(!(operand&0x80000000u)||(operand&0x0000e000u))return reject("retained_ps_operand_or_relative");
            switch(type){
            case D3DSPR_TEMP:if(number>=32)return reject("retained_ps_register_range");break;
            case D3DSPR_INPUT:if(number>=(sm3?10u:2u))return reject("retained_ps_register_range");break;
            case D3DSPR_TEXTURE:if(sm3||number>=8)return reject("retained_ps_register_range");break;
            case D3DSPR_CONST:if(number>=constants)return reject("retained_ps_register_range");used[number]=true;break;
            case D3DSPR_CONSTINT:case D3DSPR_CONSTBOOL:case D3DSPR_SAMPLER:if(number>=16)return reject("retained_ps_register_range");break;
            case D3DSPR_MISCTYPE:if(!sm3||number>1)return reject("retained_ps_register_range");break;
            case D3DSPR_COLOROUT:if(number)return reject("retained_ps_mrt_output");break;
            case D3DSPR_DEPTHOUT:if(number)return reject("retained_ps_register_range");break;
            default:return reject("retained_ps_register_type");
            }
            if(offset==1&&kind!=Declare){
                if(!(operand&D3DSP_WRITEMASK_ALL))return reject("retained_ps_empty_write_mask");
                if(kind==Define&&type!=D3DSPR_CONST)return reject("retained_ps_definition_type");
                if(kind==DefineI&&type!=D3DSPR_CONSTINT)return reject("retained_ps_definition_type");
                if(kind==DefineB&&type!=D3DSPR_CONSTBOOL)return reject("retained_ps_definition_type");
                if(kind==Kill&&type!=D3DSPR_TEMP)return reject("retained_ps_kill_type");
                if((kind==Ordinary||kind==Sample)&&type!=D3DSPR_TEMP&&type!=D3DSPR_COLOROUT&&type!=D3DSPR_DEPTHOUT)return reject("retained_ps_destination_type");
                if(type==D3DSPR_COLOROUT){
                    if(!sm3&&(color||op!=D3DSIO_MOV||(operand&D3DSP_WRITEMASK_ALL)!=D3DSP_WRITEMASK_ALL))return reject("retained_ps_sm2_color_shape");
                    color=true;colorAt=at;colorMask|=operand&D3DSP_WRITEMASK_ALL;
                }
            }
            if(matrix&&offset==3&&type==D3DSPR_CONST){
                if(number+matrix>constants)return reject("retained_ps_matrix_constant_range");
                for(UINT i=0;i<matrix;++i)used[number+i]=true;
            }
        }
        if(kind!=Declare&&kind!=Define&&kind!=DefineI&&kind!=DefineB)executable=true;
        p.slots+=cost;if(kind==Sample||kind==Kill)texture+=cost;else arithmetic+=cost;
        if(p.slots>maxSlots||(!sm3&&maxSlots<=96&&texture>32))return reject("retained_ps_slot_limit");
        at+=size_t(n)+1;
    }
    return reject("retained_ps_missing_end");
}
struct Prepared {
    Ref<IDirect3DPixelShader9> original,patched;
    IDirect3DDevice9* device=nullptr;
    UINT constant=0,slots=0;
    void clear(){original.reset();patched.reset();device=nullptr;constant=slots=0;}
    explicit operator bool()const{return device&&original.p&&patched.p;}
};
struct Result {bool eligible=false;HRESULT hr=S_FALSE;const char* stage="retained_ps_not_started";};
struct Context {
    Ref<IDirect3DPixelShader9> original,patched;
    IDirect3DDevice9* device=nullptr;
    UINT constant=0,slots=0;
    Result result{};
    void reset_all(){patched.reset();original.reset();device=nullptr;constant=slots=0;result={};}
};
inline Result prepare(IDirect3DDevice9* d,Context& ctx,Prepared& out){
    out.clear();if(!d)return {false,E_INVALIDARG,"retained_ps_device"};
    Ref<IDirect3DPixelShader9> current;HRESULT h=d->GetPixelShader(current.out());
    if(FAILED(h)||!current.p)return {false,FAILED(h)?h:S_FALSE,"retained_ps_current_shader"};
    if(ctx.original.p!=current.p||ctx.device!=d){
        ctx.reset_all();ctx.original.p=current.p;current.p->AddRef();ctx.device=d;
        ctx.result={false,S_FALSE,"retained_ps_unproved"};
        try{
            D3DCAPS9 caps{};UINT bytes=0;
            h=d->GetDeviceCaps(&caps);if(FAILED(h)){ctx.result={false,h,"retained_ps_caps"};return ctx.result;}
            h=current.p->GetFunction(nullptr,&bytes);
            if(FAILED(h)||bytes<8||bytes%4||bytes>1048576){ctx.result={false,FAILED(h)?h:S_FALSE,"retained_ps_byte_count"};return ctx.result;}
            std::vector<DWORD> code(bytes/4);h=current.p->GetFunction(code.data(),&bytes);
            if(FAILED(h)||bytes!=code.size()*4){ctx.result={false,FAILED(h)?h:S_FALSE,"retained_ps_read"};return ctx.result;}
            const UINT limit=code[0]==D3DPS_VERSION(3,0)?caps.MaxPixelShader30InstructionSlots:UINT(caps.PS20Caps.NumInstructionSlots);
            const Plan plan=rewrite(code.data(),code.size(),limit);
            if(!plan.eligible){ctx.result={false,S_FALSE,plan.stage};return ctx.result;}
            h=d->CreatePixelShader(plan.code.data(),ctx.patched.out());
            if(FAILED(h)){ctx.result={false,h,"retained_ps_native_validation"};return ctx.result;}
            ctx.constant=plan.constant;ctx.slots=plan.slots;ctx.result={true,S_OK,"retained_ps_ready"};
        }catch(const std::bad_alloc&){ctx.result={false,E_OUTOFMEMORY,"retained_ps_allocation"};return ctx.result;}
    }
    if(ctx.result.eligible){out.original.p=ctx.original.p;out.original.p->AddRef();out.patched.p=ctx.patched.p;out.patched.p->AddRef();
        out.device=d;out.constant=ctx.constant;out.slots=ctx.slots;}
    return ctx.result;
}
} // namespace bf2oe_ps_id
